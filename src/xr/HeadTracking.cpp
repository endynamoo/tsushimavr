// Minimal OpenXR head tracking. Creates an instance and a D3D12-bound session,
// then samples the HMD orientation every frame without rendering. The camera
// hook consumes the yaw/pitch values.

#define XR_USE_PLATFORM_D3D12
#define XR_USE_GRAPHICS_API_D3D12

#include "xr/HeadTracking.h"
#include "game/IaiFxGame.h"
#include "game/TrainingYardGame.h"
#include "core/SwitchFiles.h"
#include "xr/Comfort.h"
#include "xr/CombatFx.h"
#include "xr/PeripheralCues.h"
#include "xr/FlatUi.h"
#include "xr/FloatingUi.h"
#include "xr/FpsCap.h"
#include "xr/RefreshRate.h"
#include "xr/ControllerBindings.h"
#include "xr/HorseBack.h"
#include "xr/DebugPanelLayer.h"
#include "xr/FadeSpinnerLayer.h"
#include "xr/HudLayer.h"
#include "xr/HudSnapshot.h"
#include "xr/VrUiFile.h"
#include "xr/UiWindowLayer.h"  // vr-ui-layer
// vr-ui-layer: the UI capture's hand-over (feat/vr-ui-capture), built in once it is in the tree.
#if __has_include("render/UiWindowShared.h")
#include "render/UiWindowShared.h"
#define TSV_VR_UI_CAPTURE 1
#else
#define TSV_VR_UI_CAPTURE 0
#endif
#include "xr/HudLayout.h"
#include "xr/MainMenuXr.h"
#include "xr/RideSteer.h"
#include "xr/StickChord.h"
#include "xr/StickShift.h"
#include "xr/IntentLayer.h"
#include "xr/Intents.h"
#include "xr/MenuHold.h"
#include "game/R3Tap.h"
#include "game/IbukiGame.h"
#include "game/RaikenGame.h"
#include "xr/FreezePrompt.h"
#include "xr/WorldUi.h"
#include "debug/DebugTools.h"

#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "platform/ExitGuard.h"
#include "core/ModSwitches.h"
#include "game/BlockHit.h"
#include "game/BowPhysics.h"
#include "game/AirDash.h"
#include "game/AutoCalibrate.h"
#include "game/CalibrationPrompt.h"
#include "game/CameraProbe.h"
#include "game/StereoHistoryGame.h"
#include "game/SyncStereoGame.h"
#include "game/StereoGeometryGame.h"
#include "render/FgOverlayHold.h"
#include "render/FsrFrameGenGame.h"
#include "render/GameFrameGenGame.h"
#include "game/CutscenePov.h"
#include "game/CutsceneSkip.h"
#include "game/CutsceneSkipGame.h"
#include "game/MeleePhysics.h"
#include "game/ProxyInput.h"
#include "game/ProxyRenderer.h"
#include "game/MushinGame.h"
#include "game/MushinLocoGame.h"
#include "game/RoomMove.h"
#include "game/Crouch.h"
#include "game/Sneak.h"
#include "game/SneakNotice.h"
#include "game/ThreatCues.h"
#include "game/Clash.h"
#include "game/HorseCall.h"
#include "game/GestureGuard.h"
#include "game/ThumbSense.h"
#include "game/SenseControls.h"
#include "game/ControlsCard.h"
#include "game/DialogueGame.h"
#include "game/DirectAsk.h"
#include "game/PadInjectGame.h"
#include "game/KageKubi.h"
#include "game/KageKubiGame.h"
#include "game/KatanaFinish.h"
#include "game/ChiHomuraGame.h"
#include "game/InfiniteResolveGame.h"
#include "game/AutoTraverse.h"
#include "game/HandInteract.h"
#include "game/WalkupGame.h"
#include "game/HandInteractGame.h"
#include "game/ReinMount.h"
#include "game/Interaction.h"
#include "game/AutoMount.h"
#include "game/ArmSprint.h"
#include "game/Reins.h"
#include "game/StandoffProbe.h"
#include "game/TitleBackgroundGame.h"
#include "game/SeamlessBootGame.h"
#include "feature/Features.h"
#include "xr/Fade.h"
#include "render/ControllerOverlay.h"
#include "game/VrMenu.h"
#include "game/VrMainMenuGame.h"
#include "game/InGameMenuGame.h"
#include "game/BigJumpGame.h"
#include "xr/MenuGrip.h"
#include "game/MainMenuGame.h"
#include "game/HandSigns.h"
#include "game/OneHandSeal.h"
#include "game/SignPose.h"
#include "game/MapScroll.h"
#include "game/FocusGrip.h"
#include "game/GameMenuGame.h"
#include "game/PromptStopGame.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/JutsuSigns.h"
#include "game/IkazuchiGame.h"
#include "game/KanashibariGame.h"
#include "game/SumigakureGame.h"
#include "game/UramiGame.h"
#include "game/OnibiGame.h"
#include "game/TsukumoGame.h"
#include "game/JutsuLoadoutGame.h"
#include "game/jutsu/GofuGame.h"
#include "game/jutsu/HitodamaGame.h"
#include "game/KiGame.h"
#include "game/SkillTreeGame.h"
#include "game/GadgetKiGame.h"
#include "game/PrayerPose.h"
#include "game/JinState.h"
#include "game/VillagesCaptureGame.h"
#include "render/GadgetMesh.h"
#include "render/CalibrationPanel.h"
#include "render/SkipRing.h"
#include "render/VrMenuPanel.h"
#include "render/Highlight.h"
#include "render/MainDepth.h"
#include "render/NativeStereo.h"
#include "render/StereoReproject.h"
#include "render/ShaderSet.h"
#include "render/Bolt.h"
#include "render/Flame.h"
#include "debug/WideGlyphs.h"
#include "xr/BannerArt.h"
#include "render/Paper.h"
#include "render/Realm.h"
#include "game/JutsuSound.h"
#include "render/Sparks.h"
#include "render/TitleGrade.h"
#include "render/UpscaleGame.h"
#include "render/HeadsetResolutionGame.h"
#include "render/Vignette.h"
#include "platform/CrashFormat.h"
#include "platform/CrashGuard.h"
#include "platform/PatternScan.h"
#include "platform/FocusGuard.h"
#include "platform/FrameTimeMeter.h"
#include "platform/Probe.h"
#include "render/FrameCapture.h"
#include "xr/EyeRedraw.h"
#include "xr/LayerStall.h"
#include "xr/LoopTiming.h"
#include "xr/ViGEmGamepad.h"
#include "xr/XrCapture.h"

// From game/RealHit.h (not included here: its headers clash with windows.h's macros).
namespace tsv::realhit {
bool JinIsDead();
bool JinIsDowned();
}  // namespace tsv::realhit

namespace tsv::xr {
namespace {

// The crouch's press (game/Crouch.h Presser, bout 230): at a run the run ends first.
crouch::Presser g_crouchPresser;

std::atomic<bool> g_running{false};
std::atomic<bool> g_active{false};
std::atomic<float> g_yaw{0.0f};
std::atomic<float> g_pitch{0.0f};
std::atomic<bool> g_stereo{false};
std::atomic<int> g_currentEye{0};
std::atomic<float> g_stereoToe{0.35f};
std::atomic<float> g_stereoHalfIpd{3.2f};
std::thread g_thread;

XrInstance g_instance = XR_NULL_HANDLE;
XrSession g_session = XR_NULL_HANDLE;
XrSpace g_space = XR_NULL_HANDLE;
XrSystemId g_system = XR_NULL_SYSTEM_ID;

ID3D12Device* g_device = nullptr;
ID3D12CommandQueue* g_queue = nullptr;
ID3D12CommandAllocator* g_allocator = nullptr;
ID3D12GraphicsCommandList* g_list = nullptr;
ID3D12Fence* g_fence = nullptr;
HANDLE g_fenceEvent = nullptr;
UINT64 g_fenceValue = 0;

// Where the XR thread's time goes (xr/LoopTiming.h): XR thread only.
looptiming::Meter g_meter;
// Whether the eyes are drawn again this headset frame, or sent as they were (xr/EyeRedraw.h,
// eye_redraw.txt): XR thread only.
eyeredraw::Keeper g_eyeKeeper;
// xrEndFrame's time by the layers given (xr/LayerStall.h), and the stall guard (XR thread).
layerstall::EndMeter g_endMeter;
layerstall::Guard g_stallGuard;
// The game's frame-rate cap on its present path (xr/FpsCap.h, fps_cap.txt). The headset's
// display period (XR thread, from xrWaitFrame), the presents the game made in the last second
// (game thread), and the stall backoff's lowered cap (XR thread; 0 none).
std::atomic<uint64_t> g_displayPeriodNs{0};  // the rate held (fpscap::RefreshTracker)
std::atomic<float> g_fbRefreshHz{0.0f};       // XR_FB_display_refresh_rate's event, 0 none new
fpscap::RefreshTracker g_refresh;             // XR thread
std::atomic<float> g_presentRate{0.0f};
std::atomic<float> g_backoffCap{0.0f};
std::atomic<bool> g_backoffOn{true};  // fps_cap.txt `backoff`, read on the game thread
fpscap::Backoff g_fpsBackoff;         // XR thread
// headset-rate (xr/RefreshRate.h, headset_rate.txt): XR_FB_display_refresh_rate's calls (XR
// thread), the runtime's listed rates, and the 10 s check of the loop's real rate.
bool g_fbRefreshExt = false;  // the extension enabled at the instance
// controller-profiles (xr/ControllerBindings.h, controller_profiles.txt): the profiles' extensions
// enabled at the instance (by bindings::kProfiles index), XR_EXT_dpad_binding, and "touch" only.
bool g_profileExt[bindings::kProfileCount] = {};
bool g_dpadExt = false;
bool g_touchOnly = false;
// fix/vr-fg-refresh: the eye swapchains' image index this loop (-1: none), for the submit sample.
int g_eyeImageIndex[2] = {-1, -1};
PFN_xrEnumerateDisplayRefreshRatesFB g_xrEnumerateRefresh = nullptr;
PFN_xrGetDisplayRefreshRateFB g_xrGetRefresh = nullptr;
PFN_xrRequestDisplayRefreshRateFB g_xrRequestRefresh = nullptr;
float g_refreshListed[16] = {};
uint32_t g_refreshListedCount = 0;

// Microseconds on a steady clock.
uint64_t NowUs() {
    static const int64_t frequency = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f.QuadPart ? f.QuadPart : 1;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<uint64_t>(now.QuadPart / frequency * 1000000 +
                                 now.QuadPart % frequency * 1000000 / frequency);
}

// Times one stage of the XR loop from its construction (or the last Lap) to Lap.
struct StageClock {
    uint64_t at = NowUs();
    void Lap(looptiming::Stage stage) {
        const uint64_t now = NowUs();
        g_meter.Add(stage, static_cast<uint32_t>(now - at));
        at = now;
    }
};

// One single-layer swapchain per eye. With the previous shared two-layer texture
// the headset showed layer 0 as black, although its contents were correct.
XrSwapchain g_eyeSwapchain[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
uint32_t g_swapchainWidth = 0;
uint32_t g_recommendedWidth = 0, g_recommendedHeight = 0;  // the runtime's, for the HUD's log
char g_xrSystemName[XR_MAX_SYSTEM_NAME_SIZE] = {};       // for resolution.txt's record
char g_xrRuntimeName[XR_MAX_RUNTIME_NAME_SIZE] = {};
uint32_t g_swapchainHeight = 0;
DXGI_FORMAT g_swapchainFormat = DXGI_FORMAT_UNKNOWN;
std::vector<XrSwapchainImageD3D12KHR> g_eyeImages[2];
UINT g_rtvFirst[2] = {0, 0};  // first RTV of each eye in g_rtvHeap
ID3D12DescriptorHeap* g_rtvHeap = nullptr;
uint32_t g_rtvSize = 0;

XrActionSet g_actionSet = XR_NULL_HANDLE;
XrAction g_aAction = XR_NULL_HANDLE;
XrAction g_bAction = XR_NULL_HANDLE;
XrAction g_xAction = XR_NULL_HANDLE;
XrAction g_yAction = XR_NULL_HANDLE;
XrAction g_menuAction = XR_NULL_HANDLE;
XrAction g_leftStickClickAction = XR_NULL_HANDLE;
XrAction g_rightStickClickAction = XR_NULL_HANDLE;
std::atomic<uint64_t> g_rightClickTick{0};  // R3 last seen down (RightStickHeld)
XrAction g_leftStickTouchAction = XR_NULL_HANDLE;
XrAction g_leftRestTouchAction = XR_NULL_HANDLE;
XrAction g_triggerAction = XR_NULL_HANDLE;
XrAction g_gripAction = XR_NULL_HANDLE;
XrAction g_stickAction = XR_NULL_HANDLE;
XrAction g_poseAction = XR_NULL_HANDLE;
// The controllers' aim poses: the VR menu's pointers (game/VrMenu.h), read only while it is open.
XrAction g_aimAction = XR_NULL_HANDLE;
XrAction g_hapticAction = XR_NULL_HANDLE;
XrPath g_handPaths[2] = {XR_NULL_PATH, XR_NULL_PATH};
bool g_actionsReady = false;
XrSpace g_handSpace[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
XrSpace g_aimSpace[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
// The aim pose's -Z in the grip pose's axes, each hand (AimInGrip), and whether it is known.
std::atomic<float> g_aimInGrip[2][3] = {};
std::atomic<bool> g_aimInGripKnown[2] = {};
std::atomic<float> g_handPosition[2][3] = {};
// The controllers as tracked, before the reach scale (reach.txt, AutoCalibrate.h).
std::atomic<float> g_handRaw[2][3] = {};
std::atomic<float> g_reachScale{1.0f};
// Auto calibration's cue for both hands: strength and length (ns), taken by BuzzHands.
std::atomic<float> g_cueStrength{0.0f};
std::atomic<uint64_t> g_cueNs{0};
// The floor, from the runtime's STAGE space: the LOCAL origin's height above it (m), NaN
// while not known (no STAGE space, or it is not tracked).
XrSpace g_stageSpace = XR_NULL_HANDLE;
bool g_stageTried = false;
std::atomic<float> g_floorHeight{NAN};
// The calibration prompt (game/CalibrationPrompt.h): what the runtime asks to be drawn, and
// when the game was last shown in play with the prompt's pipeline already tried.
std::mutex g_promptMutex;
prompt::View g_promptView;
prompt::Panel g_promptPanel;
uint64_t g_promptTick = 0;
std::atomic<uint64_t> g_inPlayTick{0};
bool g_gameImageDrawn = false;  // XR thread: a frame with the game's image was drawn (the launcher's hand-over)
std::atomic<float> g_handOrientation[2][4] = {};
// Each controller's own turn (not the prayer pose's blend): the hand signs' (HandSigns.h).
std::atomic<float> g_handRawQ[2][4] = {};
std::atomic<bool> g_handPoseValid[2] = {false, false};
std::atomic<uint64_t> g_handPoseTick[2] = {0, 0};   // GetTickCount64 at the last valid pose
bool g_handPoseEver[2] = {false, false};
std::atomic<float> g_headPosition[3] = {};
std::atomic<float> g_headOrientation[4] = {};
std::atomic<bool> g_headPoseValid{false};
std::atomic<uint32_t> g_headSeq{0};  // seqlock around g_headSample (XR thread writes)
cameramath::HeadSample g_headSample;
std::atomic<bool> g_immersive{false};
// The floating UI (FloatingUi.h): on unless no_floating_ui.txt; the XR thread looks once a
// second. The cylinder extension, if the runtime has it, curves its screen; the runtime's
// most layers says whether the HUD's parts fit.
std::atomic<bool> g_floatingUi{true};
// flat_ui.txt (xr/FlatUi.h): the game's time stopped in play for a prompt (the input thread's
// freeze::Prompt), for the XR thread's flat UI.
std::atomic<bool> g_promptFrozen{false};
// The XR thread's: the game's flat image on the floating screen while the game waits (FlatUi.h),
// and this frame's floating screen shows an image that was rendered from the head (the flat UI or
// a game menu screen in play): the image after the UI pass, without the head's overlays.
bool g_flatUiShown = false;
// vr-ui-layer: the VR UI window (ui_window.txt, xr/UiWindow.h): the capture's UI texture this
// frame, and whether the in-game VR menu was up at the last frame (the HUD band gives way).
tsv::xr::uiwindowlayer::Source g_uiWindowSource;
bool g_uiWindowInGameLast = false;
bool g_screenFromHead = false;
bool g_cylinderExtension = false;
uint32_t g_maxLayers = 16;  // the least OpenXR allows a runtime
std::atomic<uint64_t> g_gripTick[2] = {0, 0};  // GetTickCount64 while held, or 0
std::atomic<float> g_gripValue[2] = {0.0f, 0.0f};  // the squeeze as read (GripValue)
std::atomic<uint64_t> g_gripValueTick[2] = {0, 0};   // when it was read
std::atomic<float> g_triggerValue[2] = {0.0f, 0.0f};  // the trigger as read (the Sense touch gate)
// PSVR2 Sense controllers (game/SenseControls.h, UpdateSense): the fixes act, and the hand the
// katana's draw follows (sense::Hand as an int).
std::atomic<bool> g_senseFixes{false};
std::atomic<bool> g_senseControllers{false};  // taken to be Sense (thumb sense: no thumb rest)
std::atomic<int> g_drawHand{static_cast<int>(tsv::sense::Hand::Either)};
std::string g_boundSourceNames;  // the thumb sources' names, for Auto (XR thread)
std::atomic<uint64_t> g_armSprintTick{0};       // GetTickCount64 while the arm sprint drives, or 0
std::atomic<uint64_t> g_triggerTick[2] = {0, 0};  // the same for each trigger (pulled past half)
// The fist gate (game/FistGate.h): the player's own grips for the fists (g_gripTick is the grip
// for grabs, 0 while the gate keeps it), the pose job's feed, and the gate's last answer.
std::atomic<uint64_t> g_fistGripTick[2] = {0, 0};
std::mutex g_fistGateMutex;
handtohand::Settings g_fistGateSettings;
bool g_fistGateOn = false;
bool g_fistGateEmpty[2] = {};
uint64_t g_fistGateFeedTick = 0;
std::atomic<bool> g_fistGateKnown{false};
std::atomic<bool> g_fistStance{false};
std::atomic<bool> g_fistClosedGate[2] = {};
std::atomic<bool> g_fistPunchGate[2] = {};
std::atomic<uint64_t> g_fistGateTick{0};
std::atomic<uint64_t> g_stickClickTick{0};
std::atomic<uint64_t> g_stickTouchTick{0};
// The left thumb's sensors, for the standoff's start (LeftThumbSensors): -1 not there, 0, 1.
std::atomic<int> g_leftRestSensor{-1};
std::atomic<int> g_leftStickSensor{-1};
std::atomic<float> g_leftStickAmount{0.0f};
std::atomic<float> g_leftStickUp{0.0f};  // its push up, -1 to 1 (the standoff's kick)
std::atomic<uint64_t> g_thumbSensorTick{0};
// Thumb sense (game/ThumbSense.h, thumb_rest.txt): each hand's thumb as the gestures read it
// (the XR thread writes, each PollActions), and the left one for the challenge's thread.
namespace thumbsense = tsv::thumbsense;
namespace sense = tsv::sense;
namespace controlscard = tsv::controlscard;
thumbsense::Reading g_thumb[2];
std::atomic<int> g_leftThumbDown{-1};
std::atomic<bool> g_leftThumbOnStick{false};
std::atomic<uint64_t> g_leftThumbTick{0};
// Asked again (the controllers changed: XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED).
std::atomic<bool> g_thumbSourcesAsk{true};
// The intent layer's audit of every action's bound sources (AuditBindings): asked again then too.
std::atomic<bool> g_bindingAuditAsk{true};
std::atomic<uint64_t> g_stowTick{0};
std::atomic<uint64_t> g_startPress{0};
std::atomic<uint64_t> g_yPress{0};
std::atomic<uint64_t> g_leftTriggerTick{0};
// While the player's LT reaches the game after the bow (bow_grips.txt keeps it from the game
// unless its 7th number lets it through): the game's own bow aim, for the reins (bout 239).
std::atomic<uint64_t> g_ltToGameTick{0};
std::mutex g_swordMutex;
SwordState g_sword;
uint64_t g_swordTick = 0;  // GetTickCount64 of the last SetSword
std::atomic<uint64_t> g_rideTick{0};  // GetTickCount64 of the last riding speed
std::atomic<float> g_rideSpeed{0.0f};
std::atomic<float> g_rideSteer{NAN};   // horse heading minus view heading, radians
std::atomic<float> g_rideHorse{0.0f};  // the drawn horse's world heading, radians
std::atomic<float> g_rideView{0.0f};   // the view's, which the game reads the stick by
std::atomic<uint64_t> g_rideSteerTick{0};
std::atomic<float> g_rideAim{0.0f};    // the heading the stick holds (RideAim)
std::atomic<uint64_t> g_rideAimTick{0};
std::mutex g_steerMutex;
SteerTuning g_steerTuning;
std::atomic<bool> g_rideByStick{kHorseByStickOnly};
std::atomic<int> g_horsePull{0};
std::atomic<uint64_t> g_dodgeTick{0};  // GetTickCount64 of the last B press
std::atomic<uint64_t> g_moveTick{0};  // GetTickCount64 of the last left-stick push
std::atomic<float> g_moveAngle{0.0f};  // of that push, radians
std::atomic<uint64_t> g_turnTick{0};  // GetTickCount64 of the last right-stick turn
std::atomic<float> g_turnPush{0.0f};  // of that turn: the stick, right positive
// Snap turn (turn_mode.txt, xr/Comfort.h): the turns the camera hook has not taken yet
// (radians, the game's heading), when the last one was asked for, and when it was.
std::atomic<float> g_snapPending{0.0f};
std::atomic<uint64_t> g_snapPendingTick{0};
std::atomic<uint64_t> g_snapTick{0};  // GetTickCount64 of the last snap
std::atomic<uint64_t> g_viewSnapTick{0};  // the last snap of the mod's own (NoteViewSnap)
std::atomic<bool> g_viewSnapFadeWanted{false};  // WantViewSnapFade: the pipeline for its fade
// A cutscene's view went into Jin's eyes (NoteCutsceneEyes): its fade, and that the
// vignette's pipeline is now wanted for it.
std::atomic<uint64_t> g_cutsceneEyesTick{0};
std::atomic<bool> g_cutsceneFadeWanted{false};
std::atomic<float> g_halfIpd{0.0f};
std::atomic<float> g_needTanH{0.0f};
// Each eye's tangents (left, right, up, down; left and down negative) from the last located views,
// for native stereo's probe (game/SyncStereo.h). Zero before the first frame.
std::atomic<float> g_eyeTan[2][4] = {};
std::atomic<float> g_needTanV{0.0f};
capture::Frame g_frames[2];  // images being displayed, left and right; XR thread only
// Native stereo (native_stereo.txt, docs/NATIVE-STEREO.md): this headset frame makes both eyes
// from the one middle image and its depth (render/StereoReproject.h). XR thread only.
bool g_reproject = false;
nativestereo::Settings g_reprojectSettings;  // read with g_reproject

bool ShowingPair() {
    return g_frames[0].slot >= 0 && g_frames[0].view.vr && g_frames[1].view.vr &&
           g_frames[0].view.pair != 0 && g_frames[0].view.pair == g_frames[1].view.pair;
}
// Whether a frame's copied depth is the size of its image. The game's depth at its render size
// under its upscaler (game_depth.txt scaled=1) is for the gadget meshes, whose shader reads it
// stretched; native stereo's warp (stereo_reproject.hlsl) addresses it by the image's size.
bool SlotDepthIsImageSize(const capture::Frame& frame) {
    ID3D12Resource* depth = frame.slot >= 0 ? capture::SlotDepth(frame.slot) : nullptr;
    if (!depth) return false;
    const D3D12_RESOURCE_DESC desc = depth->GetDesc();
    return desc.Width == frame.width && desc.Height == frame.height;
}
// Headset frames that showed a game image from the head, and those that showed a pair
// (ShownCounts, for native stereo's health).
std::atomic<uint64_t> g_shownVr{0};
std::atomic<uint64_t> g_shownPairs{0};
std::atomic<bool> g_sessionFocused{false};
// VISIBLE or FOCUSED: our frames are in the headset (a runtime's own menu may be over them and
// have the controllers); the head keeps the view (immersive) in both.
std::atomic<bool> g_sessionVisible{false};
std::atomic<uint64_t> g_sessionEpoch{0};
// A long press of the menu button and what follows it, one line (xr/MenuHold.h). The XR thread's.
menuhold::Watch g_menuHold;
std::atomic<uint64_t> g_headPoseTick{0};           // GetTickCount64 at the last valid view
std::atomic<uint64_t> g_recenterCount{0};
std::atomic<bool> g_letterbox{false};
float g_headCenter[3] = {0.0f, 0.0f, 0.0f};
bool g_headCentered = false;
ID3D12Resource* g_readback[2] = {nullptr, nullptr};
uint64_t g_readbackSize = 0;
uint32_t g_readbackPitch = 0;  // bytes per row in the readback buffers (256-byte lines)
uint32_t g_frameCounter = 0;

bool g_bowHeld = false;
float g_bowMaxDraw = 0.0f;
// VR archery (vr_bow.txt, VrBow.h).
std::mutex g_vrBowMutex;
vrbow::Config g_vrBowConfig;
vrbow::DrawOutput g_vrBowDraw;
uint64_t g_vrBowDrawTick = 0;
std::atomic<bool> g_vrBowOn{false};
bowgrips::Config g_bowGripConfig;  // under g_vrBowMutex, as the two below
bowgrips::Reaches g_bowReach;
uint64_t g_bowReachTick = 0;
// The bow's measured places (CameraProbe's MeasureBowReach, once a pose of Jin's) count for 200 ms,
// longer while the game's ticks are slow (game/PoseFresh.h: "no pose lately" at 9 fps after a
// death, bout 356).
uint64_t BowReachFreshMs() { return std::max<uint64_t>(200, camera::PoseFreshMs() + 100); }
std::atomic<uint32_t> g_bowLaunches{0};      // Jin's arrows launched (NoteBowLaunch)
std::atomic<bool> g_bowLaunchWatched{false};  // the launch hook is in
std::atomic<uint64_t> g_bowGripTick{0};  // while the left grip holds the bow
std::atomic<float> g_bowSteer[2] = {0.0f, 0.0f};
std::atomic<uint64_t> g_bowSteerTick{0};
// The map scroll (map_scroll.txt, MapScroll.h): its mode, the left grip's distances from the
// pose, and whether the left hand holds it.
std::atomic<int> g_mapScrollMode{static_cast<int>(mapscroll::Mode::Off)};
std::atomic<float> g_mapScrollCm{-1.0f};
std::atomic<float> g_mapScrollGadgetCm{-1.0f};
std::atomic<uint64_t> g_mapScrollTick{0};
std::atomic<bool> g_mapScrollHeld{false};
// The way to the map (MapScroll.h MapOpener): asked by the VR menu's Map row (AskGameMap: the
// asker's name, null none), walking now (MapOpening, for the inventory's Gear tab).
std::atomic<const char*> g_mapAsk{nullptr};
std::atomic<bool> g_mapOpening{false};
// The focus grip (FocusGrip.h; map_scroll.txt focus_grip, focus_end): its words, and the hand
// that holds the game's focus now (-1 none).
std::atomic<bool> g_focusGripOn{true};
std::atomic<int> g_focusEnd{static_cast<int>(mapscroll::FocusEnd::Tap)};
std::atomic<int> g_focusHand{-1};
// Gadgets on Jin's body (torso_gadgets.txt, TorsoGadgets.h).
std::mutex g_gadgetMutex;
torsogadgets::Config g_gadgetConfig;  // under g_gadgetMutex, as the two below
torsogadgets::Reaches g_gadgetReach;
uint64_t g_gadgetReachTick = 0;
std::atomic<uint64_t> g_gadgetPressTick{0};
std::atomic<int> g_gadgetPressItem{static_cast<int>(torsogadgets::Item::None)};
GadgetThrow g_gadgetThrow;  // under g_gadgetMutex
// multi_hold.txt (MultiHold.h): how many kunai (PlayGadgets) and arrows (PlayBowGrips) each hand
// holds together, 0 none (MultiHeld).
std::atomic<int> g_multiKunai[2] = {0, 0};
std::atomic<int> g_multiArrows[2] = {0, 0};
std::atomic<int> g_gadgetHeld[2] = {static_cast<int>(torsogadgets::Item::None),
                                    static_cast<int>(torsogadgets::Item::None)};
bool TrainingMode();
bool CutsceneMode();
std::atomic<int> g_trainingMelee{0};
std::atomic<int> g_trainingBow{0};
bool g_trainingArmsDone = false;
bool g_trainingSwordDone = false;
bool g_trainingBowDone = false;
bool g_trainingCutsceneDone = false;
bool g_trainingComplete = false;

void UpdateTrainingChecklist() {
    if (!TrainingMode() || g_trainingComplete) {
        return;
    }
    if (g_handPoseValid[0].load(std::memory_order_relaxed) &&
        g_handPoseValid[1].load(std::memory_order_relaxed)) {
        g_trainingArmsDone = true;
    }
    if (CutsceneMode()) {
        g_trainingCutsceneDone = true;
    }
    if (g_trainingArmsDone && g_trainingSwordDone && g_trainingBowDone &&
        g_trainingCutsceneDone) {
        g_trainingComplete = true;
        Log("training: complete arms=1 sword=1 bow=1 cutscene=1");
    }
}

uint64_t g_pulseEnd[2] = {};  // until then, a touch must not replace another pulse

void KeepPulse(int hand, uint64_t durationNs) {
    g_pulseEnd[hand] =
        std::max(g_pulseEnd[hand], GetTickCount64() + durationNs / 1000000 + 10);
}

void Vibrate(int hand, float amplitude, uint64_t durationNs) {
    if (g_hapticAction == XR_NULL_HANDLE || g_session == XR_NULL_HANDLE) {
        return;
    }
    XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
    vibration.duration = durationNs;
    vibration.frequency = XR_FREQUENCY_UNSPECIFIED;
    vibration.amplitude = amplitude;
    XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};
    info.action = g_hapticAction;
    info.subactionPath = g_handPaths[hand];
    xrApplyHapticFeedback(g_session, &info,
                          reinterpret_cast<const XrHapticBaseHeader*>(&vibration));
}

// The floor's height under the LOCAL space, from a STAGE space made the first time (once a
// second; the floor does not move). Only auto calibration uses it, for the eye height.
void LocateFloor(XrTime time) {
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    if (now - last < 1000) {
        return;
    }
    last = now;
    if (g_stageSpace == XR_NULL_HANDLE) {
        if (g_stageTried || g_session == XR_NULL_HANDLE) {
            return;
        }
        g_stageTried = true;
        uint32_t count = 0;
        XrReferenceSpaceType types[8]{};
        bool stage = false;
        if (XR_SUCCEEDED(xrEnumerateReferenceSpaces(g_session, 8, &count, types))) {
            for (uint32_t i = 0; i < count && i < 8; ++i) {
                stage = stage || types[i] == XR_REFERENCE_SPACE_TYPE_STAGE;
            }
        }
        XrReferenceSpaceCreateInfo info{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
        info.poseInReferenceSpace = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
        if (!stage || XR_FAILED(xrCreateReferenceSpace(g_session, &info, &g_stageSpace))) {
            g_stageSpace = XR_NULL_HANDLE;
            Log("xr: no STAGE space: the eye height is estimated from the arm span");
            return;
        }
        Log("xr: STAGE space for the floor's height");
    }
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    const bool valid = XR_SUCCEEDED(xrLocateSpace(g_space, g_stageSpace, time, &location)) &&
                       (location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
    g_floorHeight.store(valid ? location.pose.position.y : NAN, std::memory_order_relaxed);
}

void DestroyFloor() {
    if (g_stageSpace != XR_NULL_HANDLE) {
        xrDestroySpace(g_stageSpace);
        g_stageSpace = XR_NULL_HANDLE;
    }
    g_stageTried = false;
    g_floorHeight.store(NAN, std::memory_order_relaxed);
}

// haptics.txt (xr/Haptics.h): read by the camera update, used by every pulse.
std::atomic<bool> g_hapticsOn{true};
std::atomic<float> g_hapticsGain[3] = {1.0f, 1.0f, 1.0f};  // contact, impact, damage

haptics::Settings HapticSettings() {
    haptics::Settings s;
    s.on = g_hapticsOn.load(std::memory_order_relaxed);
    s.contact = g_hapticsGain[0].load(std::memory_order_relaxed);
    s.impact = g_hapticsGain[1].load(std::memory_order_relaxed);
    s.damage = g_hapticsGain[2].load(std::memory_order_relaxed);
    return s;
}

// Every pulse goes through the policy (Haptics.h Shape): the category says whether it is
// felt and how strongly. `taken`: an Impact of damage Jin took (haptics.txt `damage`).
void PulseHand(int hand, float amplitude, uint64_t durationNs,
               haptics::Category category = haptics::Category::Interaction, bool taken = false) {
    const haptics::Pulse p =
        haptics::Shape(category, amplitude, durationNs, HapticSettings(), taken);
    if (!(p.amplitude > 0.0f)) {
        return;
    }
    KeepPulse(hand, p.ns);
    Vibrate(hand, p.amplitude, p.ns);
}

std::mutex g_clashMutex;
haptics::GuardFeel g_clashGuard;
haptics::Attack g_clashAttack;
clash::Ring g_clashRing{0.0f, 1.0f, 0.0f};
LARGE_INTEGER g_clashStart{};  // 0: none
float g_blockDamage = -1.0f;  // the game's, of the last blocked hit on Jin (NoteBlockDamage)
uint64_t g_blockDamageTick = 0;
constexpr uint64_t kBlockDamageMs = 250;  // it goes with a clash this near it

float ClashAge() {
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    return static_cast<float>(static_cast<double>(time.QuadPart - g_clashStart.QuadPart) /
                              static_cast<double>(frequency.QuadPart));
}

std::atomic<float> g_hitPulse{0.0f};
std::atomic<float> g_hitTail{0.0f};      // a kill's tail after the hit (HitLanded)
std::atomic<float> g_punchPulse[2] = {0.0f, 0.0f};  // PunchPulse, each hand
std::atomic<float> g_tickPulse{0.0f};    // Interaction
std::atomic<float> g_contactTick{0.0f};  // Contact
std::atomic<float> g_cuePulse{0.0f};  // both hands (CuePulse), with its length
std::atomic<float> g_offTick{0.0f};   // the left hand (OffHandTick), with its length
std::atomic<unsigned> g_offTickMs{0};
std::atomic<unsigned> g_cueMs{0};
std::atomic<int> g_cueCategory{static_cast<int>(haptics::Category::Interaction)};
std::atomic<float> g_damageAmount{0.0f};  // DamageTaken, summed until the hands buzz
std::atomic<float> g_damageMost{0.0f};
std::atomic<float> g_touchBuzz[2] = {0.0f, 0.0f};
std::atomic<uint64_t> g_touchBuzzTick[2] = {0, 0};

// The drawn katana in the right hand (Haptics.h TwistFeel): from the controller's turn
// between two updates.
haptics::TwistFeel g_twistFeel;
LARGE_INTEGER g_twistTime{};
float g_twistTurn[4] = {0.0f, 0.0f, 0.0f, 1.0f};
float g_twistPlace[3] = {};

bool SwordInRightHand() {
    std::lock_guard lock(g_swordMutex);
    return g_swordTick != 0 && GetTickCount64() - g_swordTick <= 200 && g_sword.known &&
           !g_sword.stored && !g_sword.moving && !g_sword.handle &&
           g_gadgetHeld[1].load(std::memory_order_relaxed) ==
               static_cast<int>(torsogadgets::Item::None);
}

void RotateVector(const float q[4], const float v[3], float out[3]);

void FeelTwist() {
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt =
        g_twistTime.QuadPart == 0
            ? 0.0f
            : static_cast<float>(static_cast<double>(time.QuadPart - g_twistTime.QuadPart) /
                                 static_cast<double>(frequency.QuadPart));
    g_twistTime = time;
    const bool fresh = g_handPoseValid[1].load(std::memory_order_relaxed) &&
                       GetTickCount64() - g_handPoseTick[1].load(std::memory_order_relaxed) <= 100;
    float turn[4], place[3];
    for (int k = 0; k < 4; ++k) turn[k] = g_handOrientation[1][k].load(std::memory_order_relaxed);
    for (int k = 0; k < 3; ++k) place[k] = g_handRaw[1][k].load(std::memory_order_relaxed);
    const bool feel = fresh && SwordInRightHand() && HapticSettings().on;
    float spin[3];
    if (!feel || !haptics::SpinOf(g_twistTurn, turn, dt, spin)) {
        g_twistFeel.Reset();
    } else {
        // The grip pose's -Z goes out of the fist, along a held blade.
        const float out[3] = {0.0f, 0.0f, -1.0f};
        float axis[3];
        RotateVector(turn, out, axis);
        float move[3];
        for (int k = 0; k < 3; ++k) move[k] = (place[k] - g_twistPlace[k]) * 100.0f / dt;
        const haptics::Pulse p = g_twistFeel.Update(dt, spin, axis, move);
        if (p.amplitude > 0.0f && GetTickCount64() >= g_pulseEnd[1]) {
            PulseHand(1, p.amplitude, p.ns, haptics::Category::Contact);
        }
    }
    std::memcpy(g_twistTurn, turn, sizeof(turn));
    std::memcpy(g_twistPlace, place, sizeof(place));
}

// Short enough to stop by itself, and long enough to last until the next one.
void BuzzHands() {
    const float cue = g_cueStrength.exchange(0.0f, std::memory_order_relaxed);
    if (cue > 0.0f) {
        const uint64_t length = g_cueNs.load(std::memory_order_relaxed);
        PulseHand(0, std::min(1.0f, cue), length, haptics::Category::Interaction);
        PulseHand(1, std::min(1.0f, cue), length, haptics::Category::Interaction);
    }
    const float damage = g_damageAmount.exchange(0.0f, std::memory_order_relaxed);
    if (damage > 0.0f) {
        const haptics::Pulse thud =
            haptics::DamageThud(damage, g_damageMost.load(std::memory_order_relaxed));
        PulseHand(0, thud.amplitude, thud.ns, haptics::Category::Impact, true);
        PulseHand(1, thud.amplitude, thud.ns, haptics::Category::Impact, true);
    }
    const float hit = g_hitPulse.exchange(0.0f, std::memory_order_relaxed);
    static uint64_t tailAt = 0;
    static float tail = 0.0f;
    if (hit > 0.0f) {
        PulseHand(1, std::min(1.0f, hit), haptics::kHitNs, haptics::Category::Impact);
        tail = g_hitTail.exchange(0.0f, std::memory_order_relaxed);
        tailAt = tail > 0.0f ? GetTickCount64() + haptics::kHitNs / 1000000 : 0;
    }
    if (tailAt != 0 && GetTickCount64() >= tailAt) {
        const haptics::Pulse t = haptics::Landed(1.0f, true).tail;
        PulseHand(1, std::min(1.0f, tail), t.ns, haptics::Category::Impact);
        tailAt = 0;
    }
    for (int hand = 0; hand < 2; ++hand) {
        const float punch = g_punchPulse[hand].exchange(0.0f, std::memory_order_relaxed);
        if (punch > 0.0f && !(hand == 1 && hit > 0.0f)) {
            PulseHand(hand, std::min(1.0f, punch), haptics::kHitNs, haptics::Category::Impact);
        }
    }
    const float standoffCue = g_cuePulse.exchange(0.0f, std::memory_order_relaxed);
    if (standoffCue > 0.0f) {
        const uint64_t ns = static_cast<uint64_t>(g_cueMs.load(std::memory_order_relaxed)) * 1000000u;
        const auto category =
            static_cast<haptics::Category>(g_cueCategory.load(std::memory_order_relaxed));
        PulseHand(0, std::min(1.0f, standoffCue), ns, category);
        PulseHand(1, std::min(1.0f, standoffCue), ns, category);
    }
    const float offTick = g_offTick.exchange(0.0f, std::memory_order_relaxed);
    if (offTick > 0.0f) {
        const uint64_t ns = static_cast<uint64_t>(g_offTickMs.load(std::memory_order_relaxed)) * 1000000u;
        PulseHand(0, std::min(1.0f, offTick), ns, haptics::Category::Interaction);
    }
    const float tick = g_tickPulse.exchange(0.0f, std::memory_order_relaxed);
    if (tick > 0.0f && !(hit > 0.0f)) {
        PulseHand(1, std::min(1.0f, tick), 15000000, haptics::Category::Interaction);
    }
    const float contact = g_contactTick.exchange(0.0f, std::memory_order_relaxed);
    if (contact > 0.0f && !(hit > 0.0f) && !(tick > 0.0f)) {
        PulseHand(1, std::min(1.0f, contact), 15000000, haptics::Category::Contact);
    }
    {
        // Over everything else in the hands that hold the hilt. Each part lasts until after
        // the next update, and keeps the touches waiting.
        std::lock_guard lock(g_clashMutex);
        if (g_clashStart.QuadPart != 0) {
            const float strength = clash::StrengthOf(ClashAge(), g_clashRing);
            if (strength > 0.0f) {
                PulseHand(1, strength, 25000000, haptics::Category::Impact);
                PulseHand(0, strength * haptics::OtherHand(g_clashGuard.twoHands), 25000000,
                          haptics::Category::Impact);
            } else {
                g_clashStart.QuadPart = 0;
            }
        }
    }
    FeelTwist();  // under the others: it waits while they last
    const uint64_t now = GetTickCount64();
    for (int hand = 0; hand < 2; ++hand) {
        const float strength = g_touchBuzz[hand].load(std::memory_order_relaxed);
        const uint64_t tick = g_touchBuzzTick[hand].load(std::memory_order_relaxed);
        // Sense controllers (SenseControls.h): only a hand that squeezes its grip or trigger.
        const bool senseOn = g_senseFixes.load(std::memory_order_relaxed);
        const bool allowed = sense::TouchBuzzAllowed(senseOn, g_gripValue[hand].load(std::memory_order_relaxed),
                                                     g_triggerValue[hand].load(std::memory_order_relaxed));
        if (strength > 0.0f && now - tick <= 60 && !allowed) {
            static uint64_t heldBack[2] = {}, loggedAt = 0;
            ++heldBack[hand];
            if (now - loggedAt >= 10000) {
                loggedAt = now;
                Log("sense: touch buzzes held back (no grip or trigger at %.1f): %llu left, %llu right "
                    "(each 10 s at most)",
                    sense::kTouchSqueeze, static_cast<unsigned long long>(heldBack[0]),
                    static_cast<unsigned long long>(heldBack[1]));
            }
        }
        if (strength > 0.0f && now - tick <= 60 && allowed && now >= g_pulseEnd[hand]) {
            // Not PulseHand: a touch does not keep the others waiting.
            const haptics::Pulse p = haptics::Shape(haptics::Category::Contact,
                                                    std::min(1.0f, strength), 30000000,
                                                    HapticSettings());
            if (p.amplitude > 0.0f) {
                Vibrate(hand, p.amplitude, p.ns);
            }
        }
    }
}

void RotateVector(const float q[4], const float v[3], float out[3]) {
    const float x = q[0];
    const float y = q[1];
    const float z = q[2];
    const float w = q[3];
    const float tx = 2.0f * (y * v[2] - z * v[1]);
    const float ty = 2.0f * (z * v[0] - x * v[2]);
    const float tz = 2.0f * (x * v[1] - y * v[0]);
    out[0] = v[0] + w * tx + (y * tz - z * ty);
    out[1] = v[1] + w * ty + (z * tx - x * tz);
    out[2] = v[2] + w * tz + (x * ty - y * tx);
}

ID3D12RootSignature* g_rootSignature = nullptr;
ID3D12PipelineState* g_blitPso = nullptr;       // shaders/xr_blit.hlsl
ID3D12PipelineState* g_blitDebugPso = nullptr;  // xr_blit_debug.hlsl, with debug_overlay.txt
ID3D12PipelineState* g_blitSharpPso = nullptr;  // xr_blit_sharp.hlsl, with upscale.txt's sharpening
ID3D12DescriptorHeap* g_srvHeap = nullptr;
UINT g_srvSize = 0;

ID3D12RootSignature* g_panelRoot = nullptr;
ID3D12PipelineState* g_panelPso = nullptr;
ID3D12Resource* g_panelVertexBuffer = nullptr;
ID3D12Resource* g_panelIndexBuffer = nullptr;
ID3D12Resource* g_panelConstantBuffer = nullptr;
D3D12_VERTEX_BUFFER_VIEW g_panelVertexView{};
D3D12_INDEX_BUFFER_VIEW g_panelIndexView{};
void* g_panelConstantMapped = nullptr;
std::wstring g_exeDir;

const char* ResultName(XrResult result) {
    switch (result) {
        case XR_SUCCESS:
            return "XR_SUCCESS";
        case XR_ERROR_RUNTIME_FAILURE:
            return "XR_ERROR_RUNTIME_FAILURE";
        case XR_ERROR_INITIALIZATION_FAILED:
            return "XR_ERROR_INITIALIZATION_FAILED";
        case XR_ERROR_INSTANCE_LOST:
            return "XR_ERROR_INSTANCE_LOST";
        case XR_ERROR_SESSION_LOST:
            return "XR_ERROR_SESSION_LOST";
        case XR_ERROR_SESSION_NOT_RUNNING:
            return "XR_ERROR_SESSION_NOT_RUNNING";
        case XR_ERROR_SYSTEM_INVALID:
            return "XR_ERROR_SYSTEM_INVALID";
        case XR_ERROR_GRAPHICS_DEVICE_INVALID:
            return "XR_ERROR_GRAPHICS_DEVICE_INVALID";
        case XR_ERROR_EXTENSION_NOT_PRESENT:
            return "XR_ERROR_EXTENSION_NOT_PRESENT";
        default:
            return "XR_ERROR_OTHER";
    }
}

bool Check(XrResult result, const char* what) {
    if (XR_SUCCEEDED(result)) {
        return true;
    }
    Log("xr: %s failed: %s (%d)", what, ResultName(result), static_cast<int>(result));
    return false;
}

bool HasExtension(const char* name) {
    uint32_t count = 0;
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr))) {
        return false;
    }
    if (!count) {
        return false;
    }
    XrExtensionProperties* props = new XrExtensionProperties[count];
    for (uint32_t i = 0; i < count; ++i) {
        props[i] = {XR_TYPE_EXTENSION_PROPERTIES};
    }
    uint32_t written = 0;
    const XrResult result =
        xrEnumerateInstanceExtensionProperties(nullptr, count, &written, props);
    bool found = false;
    if (XR_SUCCEEDED(result)) {
        for (uint32_t i = 0; i < written; ++i) {
            if (std::strcmp(props[i].extensionName, name) == 0) {
                found = true;
                break;
            }
        }
    }
    delete[] props;
    return found;
}

// The queue for OpenXR and the mod's draws, and its own device. The queue that the game's
// swapchain presents on is best (always DIRECT, and the game's own); the game's first
// DIRECT queue is taken if no swapchain is made within 5 s. The device is asked from the
// queue, so the two always belong together.
bool WaitForDevice(ID3D12Device** device, ID3D12CommandQueue** queue) {
    for (int i = 0; i < 200; ++i) {
        ID3D12CommandQueue* chosen = probe::PresentQueue();
        const char* which = "the game's present queue";
        if (!chosen && i >= 50) {
            chosen = probe::Queue();
            which = "the game's first DIRECT queue (no swapchain yet)";
        }
        ID3D12Device* owner = nullptr;
        if (chosen && SUCCEEDED(chosen->GetDevice(IID_PPV_ARGS(&owner))) && owner) {
            owner->Release();  // the game keeps it
            *device = owner;
            *queue = chosen;
            Log("xr: D3D12 queue %p type=%d, device %p: %s", static_cast<void*>(chosen),
                static_cast<int>(chosen->GetDesc().Type), static_cast<void*>(owner), which);
            return true;
        }
        Sleep(100);
    }
    return false;
}

// A DIRECT queue of the headset's own, at high priority, on the game's device; the game's queue
// if xr_game_queue.txt is in the game folder or the queue cannot be made. Made once (kept for
// the session's retries). The images the headset reads are copies whose copy finished on the
// game's queue before Acquire hands them out (its fence), and a slot is not written again until
// the headset's GPU work on it was waited for, so no wait between the queues is needed.
ID3D12CommandQueue* HeadsetQueue(ID3D12Device* device, ID3D12CommandQueue* gameQueue) {
    static ID3D12CommandQueue* own = nullptr;
    static bool tried = false;
    if (own) {
        return own;
    }
    if (tried) {
        return gameQueue;
    }
    tried = true;
    if (switches::SwitchOn(g_exeDir, L"xr_game_queue.txt")) {
        Log("xr: the headset draws on the game's queue (xr_game_queue.txt)");
        return gameQueue;
    }
    D3D12_COMMAND_QUEUE_DESC desc{};
    desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    HRESULT hr = device->CreateCommandQueue(&desc, IID_PPV_ARGS(&own));
    if (FAILED(hr)) {
        desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        hr = device->CreateCommandQueue(&desc, IID_PPV_ARGS(&own));
    }
    if (FAILED(hr) || !own) {
        own = nullptr;
        Log("xr: the headset's own queue could not be made (0x%08X): the game's queue it is",
            static_cast<unsigned>(hr));
        return gameQueue;
    }
    Log("xr: the headset draws on its own queue %p (priority %d), not behind the game's frames",
        static_cast<void*>(own), static_cast<int>(desc.Priority));
    return own;
}

XrPath Path(const char* text) {
    XrPath path = XR_NULL_PATH;
    if (g_instance != XR_NULL_HANDLE) {
        xrStringToPath(g_instance, text, &path);
    }
    return path;
}

const char* ActionName(XrAction action);  // below (the intent layer's audit)

bool CreateActions() {
    g_handPaths[0] = Path("/user/hand/left");
    g_handPaths[1] = Path("/user/hand/right");

    XrActionSetCreateInfo setInfo{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::snprintf(setInfo.actionSetName, XR_MAX_ACTION_SET_NAME_SIZE, "gameplay");
    std::snprintf(setInfo.localizedActionSetName, XR_MAX_LOCALIZED_ACTION_SET_NAME_SIZE,
                  "Gameplay");
    setInfo.priority = 0;
    if (!Check(xrCreateActionSet(g_instance, &setInfo, &g_actionSet), "xrCreateActionSet")) {
        return false;
    }

    const auto createAction = [](XrActionType type, const char* name, const char* localized,
                                 XrAction* out) {
        XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};
        info.actionType = type;
        std::snprintf(info.actionName, XR_MAX_ACTION_NAME_SIZE, "%s", name);
        std::snprintf(info.localizedActionName, XR_MAX_LOCALIZED_ACTION_NAME_SIZE, "%s",
                      localized);
        info.countSubactionPaths = 2;
        info.subactionPaths = g_handPaths;
        return Check(xrCreateAction(g_actionSet, &info, out), name);
    };

    if (!createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "a", "A", &g_aAction) ||
        !createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "b", "B", &g_bAction) ||
        !createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "x", "X", &g_xAction) ||
        !createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "y", "Y", &g_yAction) ||
        !createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "menu", "Menu", &g_menuAction) ||
        !createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "lstick", "Left Stick Click",
                      &g_leftStickClickAction) ||
        !createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "rstick", "Right Stick Click",
                      &g_rightStickClickAction) ||
        !createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "lsticktouch", "Left Stick Touch",
                      &g_leftStickTouchAction) ||
        !createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "lresttouch", "Left Thumb Rest Touch",
                      &g_leftRestTouchAction) ||
        !createAction(XR_ACTION_TYPE_FLOAT_INPUT, "trigger", "Trigger", &g_triggerAction) ||
        !createAction(XR_ACTION_TYPE_FLOAT_INPUT, "grip", "Grip", &g_gripAction) ||
        !createAction(XR_ACTION_TYPE_VECTOR2F_INPUT, "stick", "Stick", &g_stickAction) ||
        !createAction(XR_ACTION_TYPE_POSE_INPUT, "handpose", "Hand Pose", &g_poseAction) ||
        !createAction(XR_ACTION_TYPE_POSE_INPUT, "aimpose", "Aim Pose", &g_aimAction) ||
        !createAction(XR_ACTION_TYPE_VIBRATION_OUTPUT, "haptic", "Haptic", &g_hapticAction)) {
        return false;
    }

    // controller-profiles (xr/ControllerBindings.h, docs/STEAM-FRAME.md): every profile whose
    // extension the instance has gets its own bindings; Touch first, as before. A profile the
    // runtime rejects is said and skipped (with dpad paths: tried again without them).
    const XrAction* const acts[bindings::kActs] = {
        &g_aAction, &g_bAction, &g_xAction, &g_yAction, &g_menuAction, &g_leftStickClickAction,
        &g_rightStickClickAction, &g_leftStickTouchAction, &g_leftRestTouchAction,
        &g_triggerAction, &g_gripAction, &g_stickAction, &g_poseAction, &g_aimAction,
        &g_hapticAction};
    const auto suggest = [&](const bindings::Profile& profile, bool dpad) -> XrResult {
        const std::vector<bindings::Binding> chosen = bindings::Select(profile, dpad);
        std::vector<XrActionSuggestedBinding> list;
        std::string text;
        for (const bindings::Binding& b : chosen) {
            list.push_back({*acts[static_cast<int>(b.act)], Path(b.path)});
            text += std::string(text.empty() ? "" : ", ") + ActionName(*acts[static_cast<int>(b.act)]) +
                    "=" + b.path;
        }
        XrInteractionProfileSuggestedBinding suggested{
            XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggested.interactionProfile = Path(profile.path);
        suggested.suggestedBindings = list.data();
        suggested.countSuggestedBindings = static_cast<uint32_t>(list.size());
        const XrResult result = xrSuggestInteractionProfileBindings(g_instance, &suggested);
        if (XR_SUCCEEDED(result)) {
            Log("xr bindings: suggested for %s (%s, %u%s): %s", profile.path, profile.name,
                suggested.countSuggestedBindings, dpad ? ", trackpad zones" : "", text.c_str());
        }
        return result;
    };
    int accepted = 0;
    for (int i = 0; i < bindings::kProfileCount; ++i) {
        const bindings::Profile& profile = bindings::kProfiles[i];
        if (g_touchOnly && i > 0) {
            Log("xr bindings: %s (%s) not suggested: controller_profiles.txt says touch", profile.path,
                profile.name);
            continue;
        }
        if (profile.extension && !g_profileExt[i]) {
            Log("xr bindings: %s (%s) not suggested: the runtime has no %s", profile.path,
                profile.name, profile.extension);
            continue;
        }
        const bool dpad = g_dpadExt && bindings::UsesDpad(profile);
        XrResult result = suggest(profile, dpad);
        if (XR_FAILED(result) && dpad) {
            Log("xr bindings: %s (%s) with trackpad zones refused: %s (%d); again without them",
                profile.path, profile.name, ResultName(result), static_cast<int>(result));
            result = suggest(profile, false);
        }
        if (XR_FAILED(result)) {
            Log("xr bindings: %s (%s) not suggested: the runtime refused it: %s (%d)", profile.path,
                profile.name, ResultName(result), static_cast<int>(result));
            continue;
        }
        ++accepted;
    }
    if (accepted == 0) {
        Log("xr: xrSuggestInteractionProfileBindings: the runtime took no profile");
        return false;
    }

    XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach.countActionSets = 1;
    attach.actionSets = &g_actionSet;
    if (!Check(xrAttachSessionActionSets(g_session, &attach),
               "xrAttachSessionActionSets")) {
        return false;
    }
    g_actionsReady = true;
    Log("xr: controller actions attached");
    for (int hand = 0; hand < 2; ++hand) {
        XrActionSpaceCreateInfo info{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        info.action = g_poseAction;
        info.subactionPath = g_handPaths[hand];
        info.poseInActionSpace = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
        if (XR_FAILED(xrCreateActionSpace(g_session, &info, &g_handSpace[hand]))) {
            Log("xr: hand space %d creation failed", hand);
        }
        info.action = g_aimAction;
        if (XR_FAILED(xrCreateActionSpace(g_session, &info, &g_aimSpace[hand]))) {
            Log("xr: aim space %d creation failed (the VR menu points from the grip)", hand);
        }
    }
    return true;
}

bool BoolState(XrAction action, XrPath hand) {
    XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
    info.action = action;
    info.subactionPath = hand;
    XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
    if (XR_FAILED(xrGetActionStateBoolean(g_session, &info, &state))) {
        return false;
    }
    return state.isActive && state.currentState;
}

// A thumb that rests on the left stick. Says in the log what that and the thumb rest
// report, when it changes: -1 is not there at all, then 0 and 1. A click is not a touch
// here, and nor is the thumb rest (the player wants only the stick).
bool LeftThumbRests(bool click) {
    const XrAction actions[2] = {g_leftStickTouchAction, g_leftRestTouchAction};
    int now[2] = {-1, -1};
    for (int i = 0; i < 2; ++i) {
        XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
        info.action = actions[i];
        info.subactionPath = g_handPaths[0];
        XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
        if (XR_SUCCEEDED(xrGetActionStateBoolean(g_session, &info, &state)) && state.isActive) {
            now[i] = state.currentState ? 1 : 0;
        }
    }
    g_leftStickSensor.store(now[0], std::memory_order_relaxed);
    g_leftRestSensor.store(now[1], std::memory_order_relaxed);
    g_thumbSensorTick.store(GetTickCount64(), std::memory_order_relaxed);
    static int last[3] = {-2, -2, -2};
    if (now[0] != last[0] || now[1] != last[1] || (click ? 1 : 0) != last[2]) {
        last[0] = now[0];
        last[1] = now[1];
        last[2] = click ? 1 : 0;
        char name[XR_MAX_PATH_LENGTH] = "not known";
        XrInteractionProfileState profile{XR_TYPE_INTERACTION_PROFILE_STATE};
        uint32_t size = 0;
        if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(g_session, g_handPaths[0], &profile)) &&
            profile.interactionProfile != XR_NULL_PATH &&
            XR_FAILED(xrPathToString(g_instance, profile.interactionProfile, sizeof(name), &size,
                                     name))) {
            std::snprintf(name, sizeof(name), "not readable");
        }
        Log("thumb sensors: stick touch=%d, thumb rest=%d, stick click=%d (-1 is not there), "
            "left controller %s", now[0], now[1], last[2], name);
    }
    return now[0] == 1;
}

float FloatState(XrAction action, XrPath hand) {
    XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
    info.action = action;
    info.subactionPath = hand;
    XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};
    if (XR_FAILED(xrGetActionStateFloat(g_session, &info, &state))) {
        return 0.0f;
    }
    return state.isActive ? state.currentState : 0.0f;
}

XrVector2f VectorState(XrAction action, XrPath hand) {
    XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
    info.action = action;
    info.subactionPath = hand;
    XrActionStateVector2f state{XR_TYPE_ACTION_STATE_VECTOR2F};
    if (XR_FAILED(xrGetActionStateVector2f(g_session, &info, &state)) || !state.isActive) {
        return {0.0f, 0.0f};
    }
    return state.currentState;
}

// Thumb sense (game/ThumbSense.h): how many sources the runtime bound to `action` for each
// hand (`counts`, -1 while that hand has no controller), and their paths and names (`names`).
void CountBoundSources(XrAction action, int counts[2], std::string* names) {
    XrPath profile[2] = {XR_NULL_PATH, XR_NULL_PATH};
    for (int hand = 0; hand < 2; ++hand) {
        XrInteractionProfileState state{XR_TYPE_INTERACTION_PROFILE_STATE};
        if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(g_session, g_handPaths[hand], &state))) {
            profile[hand] = state.interactionProfile;
        }
        counts[hand] = profile[hand] == XR_NULL_PATH ? -1 : 0;
    }
    XrBoundSourcesForActionEnumerateInfo info{XR_TYPE_BOUND_SOURCES_FOR_ACTION_ENUMERATE_INFO};
    info.action = action;
    uint32_t count = 0;
    if (XR_FAILED(xrEnumerateBoundSourcesForAction(g_session, &info, 0, &count, nullptr))) {
        counts[0] = counts[1] = -1;
        return;
    }
    std::vector<XrPath> sources(count);
    if (count > 0 &&
        XR_FAILED(xrEnumerateBoundSourcesForAction(g_session, &info, count, &count, sources.data()))) {
        counts[0] = counts[1] = -1;
        return;
    }
    sources.resize(count);
    for (const XrPath source : sources) {
        char path[XR_MAX_PATH_LENGTH] = "";
        uint32_t size = 0;
        if (XR_FAILED(xrPathToString(g_instance, source, sizeof(path), &size, path))) {
            path[0] = '\0';
        }
        int hand = -1;
        if (std::strncmp(path, "/user/hand/left/", 16) == 0) hand = 0;
        if (std::strncmp(path, "/user/hand/right/", 17) == 0) hand = 1;
        char name[256] = "";
        XrInputSourceLocalizedNameGetInfo nameInfo{XR_TYPE_INPUT_SOURCE_LOCALIZED_NAME_GET_INFO};
        nameInfo.sourcePath = source;
        nameInfo.whichComponents = XR_INPUT_SOURCE_LOCALIZED_NAME_INTERACTION_PROFILE_BIT |
                                   XR_INPUT_SOURCE_LOCALIZED_NAME_COMPONENT_BIT;
        if (XR_FAILED(xrGetInputSourceLocalizedName(g_session, &nameInfo, sizeof(name), &size, name))) {
            std::snprintf(name, sizeof(name), "no name");
        }
        *names += std::string(path[0] ? path : "an unnamed source") + " (" + name + "); ";
        if (hand >= 0 && counts[hand] >= 0) ++counts[hand];
    }
}

std::string ReadSmallFile(const std::wstring& path, bool* exists);  // below

// The current interaction profile of a hand, as a path ("none" without a controller).
std::string HandProfile(int hand) {
    XrInteractionProfileState state{XR_TYPE_INTERACTION_PROFILE_STATE};
    if (XR_FAILED(xrGetCurrentInteractionProfile(g_session, g_handPaths[hand], &state)) ||
        state.interactionProfile == XR_NULL_PATH) {
        return "none";
    }
    char name[XR_MAX_PATH_LENGTH] = "";
    uint32_t size = 0;
    if (XR_FAILED(xrPathToString(g_instance, state.interactionProfile, sizeof(name), &size, name))) {
        return "not readable";
    }
    return name;
}

// --- The intent layer's OpenXR side (xr/Intents.h, 2026-12-15) -------------------------------

// An action's name for the log ("rstick (Right Stick Click)").
const char* ActionName(XrAction action) {
    struct Named {
        const XrAction* action;
        const char* name;
    };
    static const Named kNames[] = {
        {&g_aAction, "a (A)"},
        {&g_bAction, "b (B)"},
        {&g_xAction, "x (X)"},
        {&g_yAction, "y (Y)"},
        {&g_menuAction, "menu (Menu)"},
        {&g_leftStickClickAction, "lstick (Left Stick Click)"},
        {&g_rightStickClickAction, "rstick (Right Stick Click)"},
        {&g_leftStickTouchAction, "lsticktouch (Stick Touch, either hand)"},
        {&g_leftRestTouchAction, "lresttouch (Thumb Rest Touch, either hand)"},
        {&g_triggerAction, "trigger (Trigger)"},
        {&g_gripAction, "grip (Grip)"},
        {&g_stickAction, "stick (Stick)"},
        {&g_poseAction, "handpose (Hand Pose)"},
        {&g_aimAction, "aimpose (Aim Pose)"},
        {&g_hapticAction, "haptic (Haptic)"},
    };
    for (const Named& n : kNames) {
        if (*n.action == action) return n.name;
    }
    return "(an unnamed action)";
}

// What the runtime bound to EVERY action (xrEnumerateBoundSourcesForAction, with each source's
// localized name), once a controller is known and again whenever the interaction profile changes.
// 2026-12-15: the right stick click's presses could not be told from the log; now the log says
// whether the runtime binds /user/hand/right/input/thumbstick/click at all.
void AuditBindings(uint64_t now) {
    static uint64_t asked = 0;
    static std::string said;
    static bool bothKnown = false;
    // At the start and on each interaction profile change; while a hand has no controller yet,
    // again every 2 s (logged only when what is bound changes).
    if (!g_bindingAuditAsk.load(std::memory_order_relaxed) && (bothKnown || now - asked < 2000)) {
        return;
    }
    if (asked != 0 && now - asked < 500) return;
    g_bindingAuditAsk.store(false, std::memory_order_relaxed);
    asked = now;
    bothKnown = HandProfile(0) != "none" && HandProfile(1) != "none";
    if (HandProfile(0) == "none" && HandProfile(1) == "none") return;  // no controller yet: nothing to say
    const XrAction actions[] = {g_aAction, g_bAction, g_xAction, g_yAction, g_menuAction,
                                g_leftStickClickAction, g_rightStickClickAction,
                                g_leftStickTouchAction, g_leftRestTouchAction, g_triggerAction,
                                g_gripAction, g_stickAction, g_poseAction, g_aimAction,
                                g_hapticAction};
    std::string all;
    for (const XrAction action : actions) {
        int counts[2] = {-1, -1};
        std::string names;
        CountBoundSources(action, counts, &names);
        char head[160];
        std::snprintf(head, sizeof(head), "%s: left %d, right %d: ", ActionName(action), counts[0],
                      counts[1]);
        all += std::string(head) + (names.empty() ? "NOTHING BOUND" : names) + "\n";
    }
    if (all == said) return;
    said = all;
    {
        const std::string left = HandProfile(0), right = HandProfile(1);
        Log("xr controllers: left %s (%s), right %s (%s)", left.c_str(), bindings::NameOf(left),
            right.c_str(), bindings::NameOf(right));
    }
    Log("xr bindings: what the runtime bound (interaction profiles: left %s, right %s; -1: no "
        "controller on that hand yet):",
        HandProfile(0).c_str(), HandProfile(1).c_str());
    size_t from = 0;
    while (from < all.size()) {
        const size_t end = all.find('\n', from);
        Log("xr bindings:   %s", all.substr(from, end - from).c_str());
        from = end == std::string::npos ? all.size() : end + 1;
    }
}

// The raw boolean actions, a slot each (xr/Intents.h RawEdges): read with isActive, before any of
// the mod's own logic (the chord, StickShift, the menus) touches them.
struct RawSlot {
    const XrAction* action;
    int hand;
    const char* name;
    const char* path;
};
inline constexpr int kRawSlots = 11;
const RawSlot kRawSlots_[kRawSlots] = {
    {&g_aAction, 1, "A", "/user/hand/right/input/a/click"},
    {&g_bAction, 1, "B", "/user/hand/right/input/b/click"},
    {&g_xAction, 0, "X", "/user/hand/left/input/x/click"},
    {&g_yAction, 0, "Y", "/user/hand/left/input/y/click"},
    {&g_menuAction, 0, "Menu", "/user/hand/left/input/menu/click"},
    {&g_leftStickClickAction, 0, "the left stick click", "/user/hand/left/input/thumbstick/click"},
    {&g_rightStickClickAction, 1, "the right stick click", "/user/hand/right/input/thumbstick/click"},
    {&g_leftStickTouchAction, 0, "the left stick touch", "/user/hand/left/input/thumbstick/touch"},
    {&g_leftStickTouchAction, 1, "the right stick touch", "/user/hand/right/input/thumbstick/touch"},
    {&g_leftRestTouchAction, 0, "the left thumb rest touch", "/user/hand/left/input/thumbrest/touch"},
    {&g_leftRestTouchAction, 1, "the right thumb rest touch", "/user/hand/right/input/thumbrest/touch"},
};
enum RawSlotIndex { kRawA, kRawB, kRawX, kRawY, kRawMenu, kRawL3, kRawR3 };
intents::RawEdges g_rawEdges;  // the pad's thread
bool g_rawDown[kRawSlots] = {};  // this poll's raw state (ReadRawEdges)
bool g_rawRose[kRawSlots] = {};  // went down this poll

// Each poll after xrSyncActions: every raw boolean, its edges logged (vr_input.txt input_edges).
void ReadRawEdges(uint64_t now) {
    const bool logEdges = intentlayer::Current().edges;
    int ups = 0;          // inputs let go in this poll
    uint64_t menuHeld = 0;  // the menu button's hold, let go in this poll
    for (int k = 0; k < kRawSlots; ++k) {
        const RawSlot& slot = kRawSlots_[k];
        XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
        info.action = *slot.action;
        info.subactionPath = g_handPaths[slot.hand];
        XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
        const bool ok = XR_SUCCEEDED(xrGetActionStateBoolean(g_session, &info, &state));
        const bool active = ok && state.isActive;
        const bool down = active && state.currentState;
        const intents::RawEdges::Out out = g_rawEdges.Update(k, active, down, now);
        g_rawRose[k] = out.edge == intents::RawEdges::Edge::Down;
        g_rawDown[k] = down;
        if (out.edge == intents::RawEdges::Edge::Up) {
            ++ups;
            if (k == kRawMenu) menuHeld = out.heldMs > 0 ? out.heldMs : 1;
        }
        if (out.activeChanged) {
            Log("xr input: %s (%s) is %s", slot.name, slot.path,
                active ? "ACTIVE: the runtime reads it"
                       : "NOT ACTIVE: nothing bound to it on this controller now (its presses "
                         "never arrive)");
        }
        if (logEdges && out.log && out.edge == intents::RawEdges::Edge::Down) {
            Log("xr input: %s DOWN (%s)", slot.name, slot.path);
        } else if (logEdges && out.log && out.edge == intents::RawEdges::Edge::Up) {
            Log("xr input: %s up after %llu ms", slot.name,
                static_cast<unsigned long long>(out.heldMs));
        }
    }
    // A long press (Virtual Desktop takes one of about 1.2 s for its own menu): watched for what
    // follows, one line (xr/MenuHold.h).
    if (menuHeld > 0) {
        const focus::Foreground foreground = focus::CurrentForeground();
        g_menuHold.Released(now, static_cast<uint32_t>(menuHeld), ups - 1, foreground.game,
                            foreground.exe);
    }
}

// Each hand's mode (ThumbSense.h Decide): thumb_rest.txt alone. What the controller reports only
// feeds the check (ThumbSense.h ControllerOf, Check), logged and kept in tsushimavr_state.txt.
struct ThumbSources {
    int rest[2] = {-1, -1};
    int stick[2] = {-1, -1};
    thumbsense::Pick pick = thumbsense::Pick::Yes;
    thumbsense::Hardware hardware = thumbsense::Hardware::Unknown;  // from the names
    thumbsense::Mode mode[2] = {thumbsense::Mode::Rest, thumbsense::Mode::Rest};
};

// The check into tsushimavr_state.txt (thumb_rest_controller=, thumb_rest_check=) when it
// changes; the launcher's "Check Thumb Rest Settings" reads it. The other lines are kept.
void SaveThumbCheck(thumbsense::Controller controller, thumbsense::Mismatch mismatch) {
    const std::wstring path = g_exeDir + vrmenu::kStateFile;
    bool exists = false;
    const std::string before = ReadSmallFile(path, &exists);
    std::string text = vrmenu::WithValue(before, thumbsense::kControllerKey, thumbsense::ControllerValue(controller));
    text = vrmenu::WithValue(text, thumbsense::kCheckKey, thumbsense::MismatchValue(mismatch));
    if (text == before) return;
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    Log("thumb sense: %s=%s, %s=%s saved in tsushimavr_state.txt%s", thumbsense::kControllerKey,
        thumbsense::ControllerValue(controller), thumbsense::kCheckKey, thumbsense::MismatchValue(mismatch),
        file ? "" : " (FAILED to write)");
}

// Each sample (the XR thread): the bound sources asked once per controller (again when the
// controllers change, and every 2 s while a hand has none), thumb_rest.txt every 2 s, and each
// hand's thumb read into g_thumb. Logs the mode of each hand when it changes, and the check.
// Nothing here moves a hand from the pick: no usage-time checks (2026-12-14, the horse call).
void UpdateThumbSense(uint64_t now) {
    static ThumbSources src;
    static thumbsense::Hand hands[2];
    static uint64_t askedTick = 0, fileTick = 0;
    static bool logged[2] = {};
    static thumbsense::Mode loggedMode[2] = {};
    static bool checked = false;
    static thumbsense::Controller savedController = thumbsense::Controller::Unknown;
    static thumbsense::Mismatch savedMismatch = thumbsense::Mismatch::None;
    bool changed = false;
    if (fileTick == 0 || now - fileTick >= 2000) {
        fileTick = now;
        bool exists = false;
        const std::string text = switches::SwitchText(g_exeDir, L"thumb_rest.txt", &exists);
        const thumbsense::Pick pick = thumbsense::ParsePick(exists, text);
        if (pick != src.pick || askedTick == 0) {
            if (pick != src.pick) changed = true;
            src.pick = pick;
            Log("thumb sense: thumb_rest.txt says %s%s", thumbsense::PickName(pick),
                exists ? "" : " (no file: the thumb rest)");
        }
    }
    const bool unknownHand = src.rest[0] < 0 || src.rest[1] < 0;
    if (g_thumbSourcesAsk.exchange(false, std::memory_order_relaxed) || askedTick == 0 ||
        (unknownHand && now - askedTick >= 2000)) {
        askedTick = now;
        int rest[2], stick[2];
        std::string restNames, stickNames;
        CountBoundSources(g_leftRestTouchAction, rest, &restNames);
        CountBoundSources(g_leftStickTouchAction, stick, &stickNames);
        g_boundSourceNames = restNames + stickNames;  // Sense's Auto (UpdateSense)
        if (rest[0] != src.rest[0] || rest[1] != src.rest[1] || stick[0] != src.stick[0] ||
            stick[1] != src.stick[1]) {
            Log("thumb sense: bound to the thumb rest's touch: %s", restNames.empty() ? "nothing" : restNames.c_str());
            Log("thumb sense: bound to the stick's touch: %s", stickNames.empty() ? "nothing" : stickNames.c_str());
            Log("thumb sense: interaction profiles: left %s, right %s", HandProfile(0).c_str(),
                HandProfile(1).c_str());
        }
        for (int hand = 0; hand < 2; ++hand) {
            if (rest[hand] != src.rest[hand] || stick[hand] != src.stick[hand]) {
                Log("thumb sense: the %s controller has %d thumb-rest source(s) and %d stick-touch "
                    "source(s) (-1: no controller yet)",
                    hand == 0 ? "left" : "right", rest[hand], stick[hand]);
                changed = true;
            }
            src.rest[hand] = rest[hand];
            src.stick[hand] = stick[hand];
        }
    }
    {
        // The names (Sense, Index, WMR, Vive wands): for the check only, never the mode.
        const char* why = "";
        const thumbsense::Hardware hw = thumbsense::HardwareOf(
            g_senseControllers.load(std::memory_order_relaxed), g_xrSystemName, g_boundSourceNames, &why);
        static bool hwLogged = false;
        if (hw != src.hardware || !hwLogged) {
            hwLogged = true;
            if (hw != src.hardware) changed = true;
            src.hardware = hw;
            Log("thumb sense: by their names the controllers %s (%s; system \"%s\")",
                hw == thumbsense::Hardware::NoRest ? "have no thumb rest" : "are not known to lack one", why,
                g_xrSystemName);
        }
    }
    if (changed) {
        for (int hand = 0; hand < 2; ++hand) {
            src.mode[hand] = thumbsense::Decide(src.pick, src.stick[hand]);
        }
        const thumbsense::Controller controller = thumbsense::ControllerOf(src.hardware, src.rest);
        const thumbsense::Mismatch mismatch = thumbsense::CheckPick(src.pick, controller);
        if (controller != thumbsense::Controller::Unknown &&
            (!checked || controller != savedController || mismatch != savedMismatch)) {
            checked = true;
            savedController = controller;
            savedMismatch = mismatch;
            Log("thumb sense: check: thumb_rest.txt %s, the controller %s: %s%s", thumbsense::PickName(src.pick),
                thumbsense::ControllerName(controller), thumbsense::MismatchText(mismatch),
                mismatch == thumbsense::Mismatch::None ? "" : " (the launcher warns: Check Thumb Rest Settings)");
            SaveThumbCheck(controller, mismatch);
        }
    }
    for (int hand = 0; hand < 2; ++hand) {
        const XrPath path = g_handPaths[hand];
        thumbsense::Sample sample;
        sample.now = now;
        const XrAction sensors[2] = {g_leftRestTouchAction, g_leftStickTouchAction};
        int read[2] = {-1, -1};
        for (int i = 0; i < 2; ++i) {
            XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
            info.action = sensors[i];
            info.subactionPath = path;
            XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
            if (XR_SUCCEEDED(xrGetActionStateBoolean(g_session, &info, &state)) && state.isActive) {
                read[i] = state.currentState ? 1 : 0;
            }
        }
        sample.rest = read[0];
        sample.stickTouch = read[1];
        const XrVector2f stick = VectorState(g_stickAction, path);
        sample.stick = std::sqrt(stick.x * stick.x + stick.y * stick.y);
        sample.stickClick = BoolState(hand == 0 ? g_leftStickClickAction : g_rightStickClickAction, path);
        g_thumb[hand] = hands[hand].Update(src.mode[hand], sample);
        if (!logged[hand] || loggedMode[hand] != g_thumb[hand].mode) {
            logged[hand] = true;
            loggedMode[hand] = g_thumb[hand].mode;
            Log("thumb sense: the %s thumb is read from %s (thumb_rest.txt %s)", hand == 0 ? "left" : "right",
                thumbsense::ModeName(g_thumb[hand].mode), thumbsense::PickName(src.pick));
        }
    }
    g_leftThumbDown.store(thumbsense::DownOf(g_thumb[0].state), std::memory_order_relaxed);
    g_leftThumbOnStick.store(g_thumb[0].mode == thumbsense::Mode::Stick, std::memory_order_relaxed);
    g_leftThumbTick.store(now, std::memory_order_relaxed);
}

// The thumb down on that hand (ThumbSense.h DownOf: -1 not known, 0, 1), as last read.
int ThumbDown(int side) { return thumbsense::DownOf(g_thumb[side].state); }
// The thumb on anything that counts (ThumbSense.h OnOf), for Ibuki.
int ThumbOn(int side) { return thumbsense::OnOf(g_thumb[side].state); }
// Read on the stick (the controller has no thumb rest).
bool ThumbOnStick(int side) { return g_thumb[side].mode == thumbsense::Mode::Stick; }

// While drawn, the right stick turns the game camera to the bow's line (modes 2 and 3),
// unless the player pushes the stick; and the string's tension is felt in both hands,
// under any pulse.
void SteerAndFeelBow(input::GamepadState* pad, const vrbow::Config& config,
                     const vrbow::DrawOutput& out, bool quiet, float stickX, float stickY,
                     uint64_t now) {
    const bool drawn = out.stage == vrbow::Stage::Drawing || out.stage == vrbow::Stage::Full;
    const uint64_t steerTick = g_bowSteerTick.load(std::memory_order_acquire);
    if (drawn && config.steer && steerTick != 0 && now - steerTick <= 150 &&
        std::hypot(stickX, stickY) < 0.3f) {
        pad->rightStickX = g_bowSteer[0].load(std::memory_order_relaxed);
        pad->rightStickY = g_bowSteer[1].load(std::memory_order_relaxed);
    }
    // Bout 108 (the owner): "give bow more weight and the bowstring less resistance so it
    // pulls heavier in the left hand but is easier to pull": the bow's hand feels the draw
    // most (it was 0.15 of the tension), the string's hand only a little (it was 0.08 + 0.3).
    if (drawn && quiet) {
        if (now >= g_pulseEnd[0]) {
            Vibrate(0, 0.10f + 0.40f * out.tension, 30000000);
        }
        if (out.tension > 0.05f && now >= g_pulseEnd[1]) {
            Vibrate(1, 0.04f + 0.12f * out.tension, 30000000);
        }
    }
}

// The bow with the grips (BowGrips.h): the left grip takes the bow from Jin's back and
// holds LT for the game, the right grip takes an arrow from his quiver, nocks it at the
// bow and draws (RT); letting go of the right grip shoots. `grips` are the player's own,
// before the sword used them.
// The right wrist's distance to the quiver: the nearer of the game's quiver and its spot, or
// -1 when neither is known.
float QuiverCm(const bowgrips::Reach& quiver) {
    if (quiver.object >= 0.0f && quiver.spot >= 0.0f) {
        return std::fmin(quiver.object, quiver.spot);
    }
    return quiver.object >= 0.0f ? quiver.object : quiver.spot;
}

// Whether the right hand is nearer the gourd on the belt than the quiver, so the quiver takes
// nothing (torsogadgets::GourdFirst; the gadgets must be on and measured lately).
bool RightHandGourdFirst(uint64_t now, const bowgrips::Reach& quiver) {
    std::lock_guard lock(g_gadgetMutex);
    if (!g_gadgetConfig.on || !g_gadgetReach.known || g_gadgetReachTick == 0 ||
        now - g_gadgetReachTick > 200) {
        return false;
    }
    return torsogadgets::GourdFirst(
        g_gadgetReach.distance[1][static_cast<int>(torsogadgets::Item::Gourd)], QuiverCm(quiver),
        g_gadgetConfig.reach);
}

// The Ki the gadgets in the hands will cost as they leave them (GadgetKi.h), but for hand `except`
// (-1 none): what else is taken must be paid beside it. The gourd is paid at the mouth.
float GadgetsInHandsKi(int except) {
    float ki = 0.0f;
    for (int side = 0; side < 2; ++side) {
        const auto item = static_cast<torsogadgets::Item>(g_gadgetHeld[side].load(std::memory_order_relaxed));
        if (side == except || !torsogadgets::Throwable(item)) {
            continue;
        }
        const int together = g_multiKunai[side].load(std::memory_order_relaxed);
        ki += gadgetki::Price(gadgetki::OfItem(item),
                              item == torsogadgets::Item::Kunai && together > 1 ? together : 1);
    }
    return ki;
}

void PlayBowGrips(input::GamepadState* pad, const vrbow::Config& config, const bool grips[2],
                  float stickX, float stickY, uint64_t now, bool reset) {
    static bowgrips::Grips machine;
    static bool wasRT = false;
    static uint64_t rtTick = 0;
    static uint64_t drawnLog = 0;
    static uint64_t secondBuzz[2] = {};  // a refused take buzzes twice
    static bool ltWas = false;
    static uint64_t ltLogged = 0, unknownLogged = 0, elsewhereLogged = 0;
    static uint64_t warnNext = 0;  // the next tremble before the game's hold limit
    static bool warnLogged = false;
    if (reset) {
        machine = bowgrips::Grips();
        wasRT = false;
    }
    bowgrips::Config gripConfig;
    bowgrips::Input in;
    {
        std::lock_guard lock(g_vrBowMutex);
        gripConfig = g_bowGripConfig;
        if (g_bowReachTick != 0 && now - g_bowReachTick <= BowReachFreshMs()) {
            in.reach = g_bowReach;
        }
    }
    in.reach.gourdFirst = RightHandGourdFirst(now, in.reach.quiver);
    const bool kiPays = gadgetki::Active();
    const float handsKi = GadgetsInHandsKi(-1);  // beside the arrow (a bomb in the left hand)
    in.reach.unpaid = kiPays && !gadgetki::CanPay(ki::Ability::Arrow, handsKi);
    in.grip[0] = grips[0];
    in.grip[1] = grips[1];
    float q[4];
    in.tracked = g_handPoseValid[0].load(std::memory_order_relaxed) &&
                 g_handPoseValid[1].load(std::memory_order_relaxed) &&
                 HandPose(0, in.bowHand, in.bowTurn) && HandPose(1, in.drawHand, q);
    in.turnKnown = in.tracked;  // the left grip's turn: the bow's stave (BowNock.h)
    in.now = now;
    {
        static uint32_t launchesSeen = 0;
        const uint32_t launches = g_bowLaunches.load(std::memory_order_acquire);
        in.gameShot = !reset && launches != launchesSeen;
        launchesSeen = launches;
        in.launchWatched = g_bowLaunchWatched.load(std::memory_order_relaxed);
    }
    const bowgrips::Output out = machine.Update(config, gripConfig, in);

    // The player's own LT (bow_grips.txt's 7th number): kept from the game while Jin's arms
    // are posed, so that only the left grip at the bow brings the bow out. In menus and
    // cutscenes (nothing measured) it passes.
    // Any LT, not only past 0.3: a light squeeze below that reached the game and opened the
    // bow's aim (bout 167).
    const bool lt = pad->leftTrigger > 0.3f;
    if (pad->leftTrigger > 0.0f && !gripConfig.playerLT && in.reach.known && !out.holdLT) {
        pad->leftTrigger = 0.0f;
        g_leftTriggerTick.store(0, std::memory_order_relaxed);
        if (lt && !ltWas && now - ltLogged >= 1000) {
            ltLogged = now;
            Log("bow: LT pressed: kept from the game (grips: LG at the bow on his back brings "
                "it out; bow_grips.txt's 7th number 1 lets LT through)");
        }
    }
    ltWas = lt;

    vrbow::DrawOutput draw;
    draw.stage = out.stage;
    draw.holdRT = out.holdRT;
    draw.apart = out.draw;  // with the grips the draw, behind the bow only (BowNock.h)
    draw.tension = out.tension;
    draw.loosed = out.loosed;
    draw.heldMs = out.heldMs;
    draw.grips = true;
    draw.bow = out.bow;
    draw.arrow = out.arrow;
    {
        std::lock_guard lock(g_vrBowMutex);
        g_vrBowDraw = draw;
        g_vrBowDrawTick = now;
    }
    g_bowGripTick.store(out.bow ? now : 0, std::memory_order_relaxed);
    if (out.holdLT) {
        pad->leftTrigger = 1.0f;
    }
    if (out.bow || out.holdRT) {
        pad->rightTrigger = out.holdRT ? 1.0f : 0.0f;  // the player's trigger does not shoot
    }
    if (out.takeLeft) {
        pad->leftShoulder = false;
    }
    if (out.takeRight) {
        pad->rightShoulder = false;
    }
    // multi_hold.txt (MultiHold.h): with an arrow in the right hand at the quiver, not nocked yet,
    // each press of RT adds one more, up to arrows_max and the arrows the player has; RT pressed
    // there never reaches the game. Loosed holding more than one: a multi-nock (the game's shot
    // fanned, the rest made beside it, CameraProbe.cpp). Let go with no shot: all put back.
    {
        static multihold::Counter arrows;
        if (reset) {
            arrows.Reset();
        }
        const multihold::Config multi = camera::MultiHoldConfig();
        const int before = arrows.count();
        multihold::Input mi;
        mi.holding = multi.on && out.arrow;
        const bool early = out.stage != vrbow::Stage::Nocked && out.stage != vrbow::Stage::Drawing &&
                           out.stage != vrbow::Stage::Full;
        const bowgrips::Reach& at = in.reach.quiver;
        float quiverCm = at.object;
        if (at.spot >= 0.0f && (quiverCm < 0.0f || at.spot < quiverCm)) {
            quiverCm = at.spot;
        }
        mi.atSource = mi.holding && early &&
                      (at.in || multihold::AtSource(quiverCm, gripConfig.quiverReach, multi.sourceShare));
        mi.trigger = g_handPaths[1] != XR_NULL_PATH ? FloatState(g_triggerAction, g_handPaths[1]) : 0.0f;
        mi.most = multi.arrowsMax;
        mi.stock = !mi.holding ? -1
                   : kiPays    ? gadgetki::HowMany(ki::Ability::Arrow, handsKi)
                               : camera::HoldStock(multihold::Kind::Arrow);
        const multihold::Output m = arrows.Update(mi);
        if (m.keepTrigger && !out.bow && !out.holdRT) {
            pad->rightTrigger = 0.0f;  // the bow's RT is its own already
        }
        switch (m.event) {
            case multihold::Event::Added:
                Log("multi-hold: RG at the quiver (%.0f cm): RT added an arrow, %d held (at most %d: arrows_max "
                    "%d, the player has %d, -1 not counted)",
                    quiverCm, m.count, m.limit, multi.arrowsMax, mi.stock);
                PulseHand(1, 0.35f, 18000000);
                break;
            case multihold::Event::Full:
                Log("multi-hold: RG at the quiver: RT pressed with %d arrows held, the most (arrows_max %d)",
                    m.count, multi.arrowsMax);
                PulseHand(1, 0.15f, 40000000);
                break;
            case multihold::Event::NoStock:
                Log("multi-hold: RG at the quiver: RT pressed with %d arrows held, all the player has (%d)",
                    m.count, mi.stock);
                if (kiPays) {
                    gadgetki::Refuse(ki::Ability::Arrow, "as one more was asked for at the quiver",
                                     handsKi + gadgetki::Price(ki::Ability::Arrow, m.count));
                    break;
                }
                PulseHand(1, 0.25f, 150000000);
                break;
            default:
                break;
        }
        if ((out.event == bowgrips::Event::Loose || out.event == bowgrips::Event::GameShot) && before >= 2) {
            camera::RequestMultiNock(before, multi.fanDeg);
            Log("multi-hold: %s holding %d arrows: a multi-nock, %.1f deg apart (fan_deg), centred on the aim",
                out.event == bowgrips::Event::Loose ? "loosed" : "the game shot", before, multi.fanDeg);
            arrows.Reset();
        } else if (m.event == multihold::Event::Ended && m.ended >= 2) {
            Log("multi-hold: RG let go of %d arrows held together with no shot (%s): all put back, none spent",
                m.ended, bowgrips::Event::LetDown == out.event ? "let down" : "not loosed");
        }
        g_multiArrows[1].store(multi.on && out.arrow ? arrows.count() : 0, std::memory_order_relaxed);
    }
    SteerAndFeelBow(pad, config, draw, out.event == bowgrips::Event::None, stickX, stickY, now);

    const float cm = out.apart * 100.0f;
    const float drawn = out.draw * 100.0f;  // from the rest, behind the bow (DrawLength)
    const bowgrips::Reaches& r = in.reach;
    const bownock::Config& nk = gripConfig.nock;
    // A refused take near the thing (or where nothing is measured): said, and a double buzz.
    const auto refused = [&](int hand, const char* grip, const char* thing,
                             const bowgrips::Reach& at, float reach) {
        const bool close = bowgrips::Near(at, reach);
        const bool unknown = out.refusal == bowgrips::Refusal::NotKnown ||
                             out.refusal == bowgrips::Refusal::HandLost;
        // A grip meant for something else (the hilt, the scabbard, the gourd, a hand in front
        // of him): no buzz, and no REFUSED (bouts 100-199: 509 of 518 placed, each with a double
        // buzz on top of the sword's own). Said at most every 3 s.
        if (bowgrips::MeantElsewhere(out.refusal)) {
            if (close && now - elsewhereLogged >= 3000) {
                elsewhereLogged = now;
                Log("bow: %s pressed %.0f cm from %s and %.0f from its spot: left to the other "
                    "thing (%s); the sword %s%s", grip, at.object, thing, at.spot,
                    bowgrips::RefusalName(out.refusal), r.swordOut ? "out" : "away",
                    out.bow ? ", the bow held" : "");
            }
            return;
        }
        if (close) {
            PulseHand(hand, 0.5f, 25000000);
            secondBuzz[hand] = now + 90;
        }
        if (close || (unknown && now - unknownLogged >= 1000)) {
            unknownLogged = unknown ? now : unknownLogged;
            Log("bow: %s pressed %.0f cm from %s and %.0f from its spot (within %.0f cm takes "
                "it; -1 is not known): REFUSED, %s; the sword %s%s", grip, at.object, thing,
                at.spot, reach, bowgrips::RefusalName(out.refusal), r.swordOut ? "out" : "away",
                out.bow ? ", the bow held" : "");
        }
    };
    for (int hand = 0; hand < 2; ++hand) {
        if (secondBuzz[hand] != 0 && now >= secondBuzz[hand]) {
            secondBuzz[hand] = 0;
            PulseHand(hand, 0.5f, 25000000);
        }
    }
    if (out.swordGone) {
        Log("bow: the sword left the right hand: LT held, the bow comes out");
        PulseHand(0, 0.4f, 20000000);
    }
    switch (out.event) {
        case bowgrips::Event::TookBow:
            Log("bow: LG took the bow (%.0f cm from its spot over the left shoulder, where it is "
                "taken; -1 is not known): LT held for the game%s",
                r.bow.spot,
                out.swordOut ? "; the sword is out: LT waits until RG lets go of it (it drops)" : "");
            PulseHand(0, 0.6f, 40000000);
            break;
        case bowgrips::Event::BowMissed:
            refused(0, "LG", "the bow's spot over the left shoulder", r.bow, gripConfig.bowReach);
            break;
        case bowgrips::Event::PutAway:
            Log("bow: LG let go: the bow put away (LT up)%s",
                wasRT ? ", the draw cancelled" : "");
            PulseHand(0, 0.4f, 30000000);
            break;
        case bowgrips::Event::TookArrow:
            Log("bow: RG took an arrow from the quiver (%s; %.0f cm from the game's quiver, "
                "%.0f from the spot)%s%s",
                bowgrips::QuiverName(gripConfig.quiver), r.quiver.object, r.quiver.spot,
                out.bow ? "" : ", before the bow",
                out.swordOut && !out.bow
                    ? "; the sword is out: the game puts it away when LG takes the bow"
                    : "");
            PulseHand(1, 0.5f, 30000000);
            break;
        case bowgrips::Event::ArrowMissed:
            if (out.refusal == bowgrips::Refusal::Unpaid) {
                gadgetki::Refuse(ki::Ability::Arrow,
                                 out.arrow ? "as it came to the string" : "at the quiver", handsKi);
            } else if (gripConfig.quiver == bowgrips::Quiver::None) {
                Log("bow: NOCK MISSED: RG pressed with hands %.0f cm apart: not at the string "
                    "(within %.0f cm of the string, %.0f behind the rest, and %.0f deg of "
                    "square nocks; snap %d)", cm,
                    (nk.snap ? nk.string : config.nockRadius) * 100.0f, nk.brace * 100.0f,
                    nk.angle, nk.snap ? 1 : 0);
                PulseHand(1, 0.5f, 25000000);
                secondBuzz[1] = now + 90;
            } else if (out.refusal == bowgrips::Refusal::Empty) {
                // None left (quiver_mesh.txt): the gadgets' empty buzz, once, no REFUSED.
                Log("bow: RG at the quiver (%.0f cm from the game's quiver, %.0f from the "
                    "spot): no arrows left of the kind the bow is set to, nothing taken",
                    r.quiver.object, r.quiver.spot);
                PulseHand(1, 0.25f, 150000000);
            } else {
                refused(1, "RG", "the game's quiver", r.quiver, gripConfig.quiverReach);
            }
            break;
        case bowgrips::Event::Nocked:
            // The lock: a clear tick in both hands (bow_nock.txt; it was 0.35 and 0.2 for
            // 15 ms, the right hand's hard to tell from the quiver's).
            if (out.nockString) {
                Log("bow: nocked at the string: the arrow hand %.1f cm from the string (within "
                    "%.0f snaps), %.1f from the nocking point (%.0f cm behind the rest), %.0f cm "
                    "behind the bow, %.0f deg off square to it (within %.0f); hands %.0f cm "
                    "apart, drawn %.0f; the draw starts at %.0f cm", out.nockCm,
                    nk.string * 100.0f, out.nockPointCm, nk.brace * 100.0f, out.nockBehindCm,
                    out.nockAngle, nk.angle, cm, drawn, out.drawFrom * 100.0f);
            } else if (nk.snap) {
                Log("bow: nocked, hands %.0f cm apart (the bow's turn not known: the old %.0f "
                    "cm between the hands)", cm, config.nockRadius * 100.0f);
            } else {
                Log("bow: nocked, hands %.0f cm apart (snap 0: within %.0f), %.0f deg off "
                    "square to the bow", cm, config.nockRadius * 100.0f, out.nockAngle);
            }
            PulseHand(1, 0.7f, 25000000);
            PulseHand(0, 0.6f, 25000000);
            break;
        case bowgrips::Event::NockRefused:
            Log("bow: NOCK MISSED: the arrow hand %.1f cm from the string (within %.0f), %.1f "
                "from the nocking point, %.0f cm behind the bow, but %.0f deg off square to it "
                "(within %.0f takes it): far along the string", out.nockCm, nk.string * 100.0f,
                out.nockPointCm, out.nockBehindCm, out.nockAngle, nk.angle);
            break;
        case bowgrips::Event::Drawing:
            Log("bow: drawn %.0f cm: RT down (hands %.0f cm apart)", drawn, cm);
            PulseHand(1, 0.25f, 10000000);
            break;
        case bowgrips::Event::Full:
            Log("bow: drawn %.0f cm: full draw (hands %.0f cm apart)", drawn, cm);
            PulseHand(1, 0.7f, 20000000);
            PulseHand(0, 0.5f, 20000000);
            break;
        case bowgrips::Event::Loose:
            Log("bow: RG let go: loosed at %.0f cm, tension %.2f (most), RT held %llu ms%s",
                drawn, out.loosed, static_cast<unsigned long long>(out.heldMs),
                out.holdRT ? ", kept down to the least hold" : "");
            PulseHand(1, 1.0f, 50000000);
            PulseHand(0, 0.4f + 0.5f * out.loosed, 70000000);
            break;
        case bowgrips::Event::LetDown:
            Log("bow: RG let go: let down at %.0f cm (not drawn past %.0f): no shot", drawn,
                out.drawFrom * 100.0f);
            break;
        case bowgrips::Event::Dropped:
            if (out.bow && out.nockCm >= 0.0f && out.nockString) {
                Log("bow: NOCK MISSED: RG let go of the arrow before it was nocked (hands %.0f "
                    "cm apart; the nearest it came was %.1f cm from the string, %.1f from the "
                    "nocking point, %.0f cm %s the bow, %.0f deg off square to it; within %.0f "
                    "cm of the string, behind the bow, and %.0f deg nocks)", cm, out.nockCm,
                    out.nockPointCm, std::fabs(out.nockBehindCm),
                    out.nockBehindCm > 0.0f ? "behind" : "IN FRONT OF", out.nockAngle,
                    nk.string * 100.0f, nk.angle);
            } else if (out.bow && out.nockCm >= 0.0f) {
                Log("bow: NOCK MISSED: RG let go of the arrow before it was nocked (hands %.0f "
                    "cm apart; the nearest it came was %.0f cm from the bow hand; within %.0f "
                    "nocks)", cm, out.nockCm, config.nockRadius * 100.0f);
            } else {
                Log("bow: RG let go of the arrow before it was nocked (hands %.0f cm apart%s)",
                    cm, out.bow ? "" : ", the bow not held");
            }
            break;
        case bowgrips::Event::GameShot:
            Log("bow: the GAME shot the arrow by itself, RT held %llu ms (%s; its hold limit is "
                "about %llu): the draw ends, RT up; RG %s, then a new arrow from the quiver",
                static_cast<unsigned long long>(out.heldMs),
                in.gameShot ? "its launch seen" : "the launch is not watched: taken as shot",
                static_cast<unsigned long long>(bowgrips::kGameHoldMs),
                grips[1] ? "holds nothing until it is let go" : "is open");
            PulseHand(1, 1.0f, 50000000);
            PulseHand(0, 0.4f + 0.5f * out.loosed, 70000000);
            break;
        case bowgrips::Event::None:
            break;
    }
    // The game's hold limit nears (kGameHoldMs): the draw hand trembles, harder to the end,
    // so the player looses before the game does.
    if ((out.stage == vrbow::Stage::Drawing || out.stage == vrbow::Stage::Full) &&
        out.rtMs + bowgrips::kHoldWarnMs >= bowgrips::kGameHoldMs &&
        out.rtMs < bowgrips::kGameHoldMs && now >= warnNext) {
        const float left = static_cast<float>(bowgrips::kGameHoldMs - out.rtMs) /
                           static_cast<float>(bowgrips::kHoldWarnMs);
        PulseHand(1, 0.3f + 0.5f * (1.0f - left), 15000000);
        warnNext = now + 110;
        if (!warnLogged) {
            warnLogged = true;
            Log("bow: drawn %llu ms: the game shoots by itself at about %llu, the draw hand "
                "trembles until then (let go of RG to shoot)",
                static_cast<unsigned long long>(out.rtMs),
                static_cast<unsigned long long>(bowgrips::kGameHoldMs));
        }
    }
    if (!out.holdRT) {
        warnLogged = false;
    }
    // Twice a second while drawn: how far.
    if ((out.stage == vrbow::Stage::Drawing || out.stage == vrbow::Stage::Full) &&
        out.event == bowgrips::Event::None && now - drawnLog >= 500) {
        drawnLog = now;
        Log("bow: drawn %.0f cm, tension %.2f%s", drawn, out.tension,
            drawn <= 0.0f && cm > 10.0f ? " (the hand is not behind the bow: no draw)" : "");
    }
    if (out.holdRT != wasRT) {
        if (!out.holdRT) {
            Log("bow: RT up after %llu ms", static_cast<unsigned long long>(now - rtTick));
        }
        rtTick = now;
        wasRT = out.holdRT;
    }
}

// VR archery with the triggers (vr_bow.txt's 6th number 0), or with the grips (the default,
// PlayBowGrips). After the sword, so the bow has the last word on RT and the right stick.
// While the left trigger holds the bow up (the game's LT, as before), the right trigger no
// longer reaches the game: it nocks and draws, and the mod holds RT for the draw. While
// drawn, the right stick turns the game camera to the bow's line (the camera hook works that
// out, AimBow), unless the player pushes the stick.
void PlayBow(input::GamepadState* pad, float stickX, float stickY, const bool grips[2]) {
    static vrbow::Draw draw;
    static bool wasRT = false;
    static uint64_t rtTick = 0;
    static bool wasOn = false;
    static bool wasGrips = false;
    vrbow::Config config;
    {
        std::lock_guard lock(g_vrBowMutex);
        config = g_vrBowConfig;
    }
    const uint64_t now = GetTickCount64();
    if (!config.on || !config.grips) {
        g_multiArrows[1].store(0, std::memory_order_relaxed);  // multi_hold.txt: the grips' only
    }
    if (!config.on) {
        if (wasOn) {
            draw = vrbow::Draw();
            wasRT = false;
            std::lock_guard lock(g_vrBowMutex);
            g_vrBowDraw = vrbow::DrawOutput();
            g_vrBowDrawTick = 0;
        }
        g_bowGripTick.store(0, std::memory_order_relaxed);
        wasOn = false;
        return;
    }
    const bool switched = !wasOn || config.grips != wasGrips;
    wasOn = true;
    wasGrips = config.grips;
    if (config.grips) {
        PlayBowGrips(pad, config, grips, stickX, stickY, now, switched);
        return;
    }
    g_bowGripTick.store(0, std::memory_order_relaxed);
    if (switched) {
        draw = vrbow::Draw();
        wasRT = false;
    }
    vrbow::DrawInput in;
    in.bowUp = pad->leftTrigger > 0.3f;
    float q[4];
    in.tracked = g_handPoseValid[0].load(std::memory_order_relaxed) &&
                 g_handPoseValid[1].load(std::memory_order_relaxed) &&
                 HandPose(0, in.bowHand, q) && HandPose(1, in.drawHand, q);
    in.trigger = pad->rightTrigger;
    // Too little Ki for an arrow (GadgetKi.h): RT nocks none.
    {
        static bool refused = false;
        const vrbow::Stage stage = g_vrBowDraw.stage;  // written on this thread only: the last update's
        const bool nocked = stage == vrbow::Stage::Nocked || stage == vrbow::Stage::Drawing ||
                            stage == vrbow::Stage::Full;
        const bool down = in.trigger > 0.55f;
        if (in.bowUp && !nocked && in.trigger > 0.0f && gadgetki::Active() &&
            !gadgetki::CanPay(ki::Ability::Arrow)) {
            if (down && !refused) {
                refused = true;
                gadgetki::Refuse(ki::Ability::Arrow, "as RT would nock it");
            }
            in.trigger = 0.0f;
            pad->rightTrigger = 0.0f;  // nor the game's own draw
        }
        refused = refused && down;
    }
    {
        static uint32_t launchesSeen = 0;
        const uint32_t launches = g_bowLaunches.load(std::memory_order_acquire);
        in.gameShot = launches != launchesSeen;
        launchesSeen = launches;
    }
    in.now = now;
    vrbow::DrawOutput out = draw.Update(config, in);
    out.bow = out.arrow = out.stage != vrbow::Stage::Idle;
    {
        std::lock_guard lock(g_vrBowMutex);
        g_vrBowDraw = out;
        g_vrBowDrawTick = now;
    }
    if (out.stage != vrbow::Stage::Idle || out.holdRT) {
        pad->rightTrigger = out.holdRT ? 1.0f : 0.0f;
    }
    SteerAndFeelBow(pad, config, out, out.event == vrbow::Event::None, stickX, stickY, now);

    const float cm = out.apart * 100.0f;
    switch (out.event) {
        case vrbow::Event::Raised:
            Log("bow: raised (LT), hands %.0f cm apart%s", cm, in.tracked ? "" : ", NOT tracked");
            break;
        case vrbow::Event::Lowered:
            Log("bow: lowered (LT let go)");
            break;
        case vrbow::Event::Nocked:
            Log("bow: nocked, hands %.0f cm apart", cm);
            PulseHand(1, 0.35f, 15000000);
            break;
        case vrbow::Event::Missed:
            Log("bow: right trigger %.0f cm from the bow hand: not nocked (within %.0f cm "
                "nocks)", cm, config.nockRadius * 100.0f);
            break;
        case vrbow::Event::Unnocked:
            Log("bow: let go at %.0f cm, before the draw: no shot", cm);
            break;
        case vrbow::Event::Drawing:
            Log("bow: drawing, RT down at %.0f cm", cm);
            PulseHand(1, 0.25f, 10000000);
            break;
        case vrbow::Event::Full:
            Log("bow: full draw at %.0f cm", cm);
            PulseHand(1, 0.7f, 20000000);
            PulseHand(0, 0.5f, 20000000);
            break;
        case vrbow::Event::Loose:
            Log("bow: LOOSE at %.0f cm, tension %.2f (most), RT held %llu ms%s", cm, out.loosed,
                static_cast<unsigned long long>(out.heldMs),
                out.holdRT ? ", kept down to the least hold" : "");
            PulseHand(1, 1.0f, 50000000);
            PulseHand(0, 0.4f + 0.5f * out.loosed, 70000000);
            break;
        case vrbow::Event::GameShot:
            Log("bow: the GAME shot the arrow by itself, RT held %llu ms (its hold limit is "
                "about %llu): the draw ends, RT up; press RT at the bow again to nock",
                static_cast<unsigned long long>(out.heldMs),
                static_cast<unsigned long long>(bowgrips::kGameHoldMs));
            PulseHand(1, 1.0f, 50000000);
            PulseHand(0, 0.4f + 0.5f * out.loosed, 70000000);
            break;
        case vrbow::Event::None:
            break;
    }
    if (out.holdRT != wasRT) {
        if (!out.holdRT) {
            Log("bow: RT up after %llu ms", static_cast<unsigned long long>(now - rtTick));
        }
        rtTick = now;
        wasRT = out.holdRT;
    }
}

// Gadgets taken from places on Jin's body with the grips (TorsoGadgets.h,
// torso_gadgets.txt): the gourd held at the mouth makes its hand's trigger (RG/RT, LG/LT) the
// game's heal, a kunai thrown presses RB. After the sword and the bow, which come first (the
// bow keeps its triggers when it has them). `grips` are the player's own.
std::atomic<bool> g_gadgetGrip[2] = {};  // the grip took a gadget: the sword leaves it

// The thumb down on that hand: on its thumb rest, or on the stick where there is none
// (thumb sense, game/ThumbSense.h).
bool ThumbOnRest(int side) { return ThumbDown(side) == 1; }

// The gesture guard (game/GestureGuard.h, docs/GESTURES.md; vr_input.txt gesture_guard): the
// stances that hold the hands are noted each input frame (NoteGestureOwners; the whistle in
// PlayHorseCall), and the horse call, the map scroll, the focus grip, the belt gadgets and the
// jutsu clap and seals ask it before they fire. The input thread only.
gestureguard::Guard g_gestureGuard;
// The war horn's side of it (ChallengeOverhaul.h; the pose job's, NoteHornHands): the hands that
// hold the horn to the lips (with when, so a stopped pose job frees them), and back from the input
// frame: the owner holding the horn off and each thumb on its rest or stick (-1 not known).
std::atomic<uint8_t> g_hornHands{0};
std::atomic<uint64_t> g_hornHandsAt{0};
std::atomic<int> g_hornHeldBy{static_cast<int>(gestureguard::Owner::Count)};
std::atomic<int> g_hornThumb[2] = {-1, -1};

// The owner that holds `g` off for `side` (-1 either hand) now, or Owner::Count.
gestureguard::Owner GuardOwner(gestureguard::Gesture g, int side, uint64_t now) {
    return g_gestureGuard.HeldOff(g, side, now);
}

// A hold-off happened (`what`: what it kept from firing): counted, and logged at most every 2 s
// a gesture.
void GuardReport(gestureguard::Gesture g, gestureguard::Owner by, int side, uint64_t now, const char* what) {
    namespace gg = gestureguard;
    if (by == gg::Owner::Count || !g_gestureGuard.Report(g, by, now)) return;
    const uint8_t mask = side < 0 ? gg::kBoth : gg::HandBit(side);
    Log("gesture guard: %s held off by %s%s: %s (vr_input.txt gesture_guard off lets it through)",
        gg::GestureName(g), gg::OwnerName(by),
        (g_gestureGuard.Hands(by) & mask) != 0 ? "" : " (just after it ended)", what);
}

// With the guard off (a test): `g` fired now while `by` would have held it off.
void GuardLetThrough(gestureguard::Gesture g, int side, uint64_t now) {
    namespace gg = gestureguard;
    if (g_gestureGuard.settings().on) return;
    gg::Guard probe = g_gestureGuard;
    probe.Set(gg::Settings{});
    const gg::Owner by = probe.HeldOff(g, side, now);
    if (by == gg::Owner::Count) return;
    Log("gesture guard: OFF (vr_input.txt gesture_guard off): %s fired during %s; on, it would have "
        "been held off",
        gg::GestureName(g), gg::OwnerName(by));
}

// The horse call (HorseCall.h, horse_call.txt): a thumb on either thumb rest with that hand
// at the mouth, as a whistle, presses the game's call.
// Kage-Kubi's smoke (KageKubi.h SmokeDrop): once the cut killed him, the game's own smoke bomb
// is asked for as Jin's quick-fire tool and thrown with RB (its flight turned onto him in the
// ammo's launch, CameraProbe.cpp), then the player's own choice put back. With `smoke cost 0`
// the throw's spend is kept, and with none left one is given first (spent by the throw).
// The torso gadgets are throwing (a tool asked for, RB, a throw waiting or the player's choice
// still to be put back): Kage-Kubi's smoke waits for them (PlayGadgets sets it).
std::atomic<bool> g_gadgetsBusy{false};

void DropKageSmoke(input::GamepadState* pad) {
    static kagekubi::SmokeDrop drop;
    static uint64_t pressedAt = 0;
    const uint64_t now = GetTickCount64();
    float place[3];
    if (!drop.busy() && kagekubi::TakeSmokeAsk(place)) {
        const int mine = camera::QuickFireChoice(-1);
        drop.Ask(now, mine);
        pressedAt = 0;
        const kagekubi::Settings s = kagekubi::Current();
        const int count = camera::SmokeBombCount();
        bool given = false;
        if (kagekubi::TopUp(s.smokeCost && !gadgetki::Active(), count)) {
            given = camera::GiveSmokeBomb();
        }
        kagekubi::NoteToppedUp(given);
        Log("%s: smoke: Jin has %d smoke bomb(s)%s; his quick-fire choice %d; asking for the "
            "smoke bomb (19)",
            kagekubi::kName, count, given ? " (one given)" : s.smokeCost ? " (smoke cost 1)" : "",
            mine);
    }
    if (!drop.busy()) {
        return;
    }
    const int tool = camera::QuickFireTool(-1);
    const kagekubi::DropOut out =
        drop.Update(now, tool, kagekubi::SmokeLaunchedSince(pressedAt),
                    g_gadgetsBusy.load(std::memory_order_relaxed));
    if (out.select >= 0) {
        camera::QuickFireTool(out.select);
    }
    if (out.rb) {
        pad->rightShoulder = true;
    }
    if (out.event == kagekubi::DropEvent::Selected) {
        pressedAt = now;  // RB goes down now
    }
    if (out.restore >= 0) {
        const int was = camera::QuickFireChoice(out.restore);
        Log("%s: smoke: the player's quick-fire choice put back to %d (it was %d)",
            kagekubi::kName, out.restore, was);
    }
    kagekubi::SmokeDropEvent(out.event, now, tool);
}

// vr_input.txt's direct-ask words (DirectAsk.h), read every 2 s; a change is logged.
void ReadDirectAsks(uint64_t now) {
    namespace da = directask;
    static uint64_t read = 0;
    static bool logged = false;
    static da::Config was;
    if (read != 0 && now - read < 2000) {
        return;
    }
    read = now;
    std::string text;
    {
        std::ifstream file(g_exeDir + L"vr_input.txt");
        text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    const da::Config next = da::Parse(text);
    da::SetConfig(next);
    {
        // The gesture guard's word (GestureGuard.h): gesture_guard on|off.
        static bool guardLogged = false;
        const gestureguard::Settings guard = gestureguard::Parse(text);
        if (!guardLogged || guard != g_gestureGuard.settings()) {
            guardLogged = true;
            Log("gesture guard: vr_input.txt gesture_guard %s (%s)", guard.on ? "on" : "off",
                guard.on ? "the jutsu clap, the seals and both free fists hold off the horse call, the map "
                           "scroll, the focus grip and the belt gadgets (and 0.5 s after); the horse call's "
                           "whistle holds off the clap and the seals"
                         : "nothing is held off; a gesture that fires during a stance is logged");
        }
        g_gestureGuard.Set(guard);
    }
    {
        // The intent layer's words (xr/Intents.h): intents, input_edges, crouch_putaway.
        static intents::Settings saidIntents;
        static bool intentsLogged = false;
        const intents::Settings mine = intents::Parse(text);
        intentlayer::SetSettings(mine);
        if (!intentsLogged || mine != saidIntents) {
            intentsLogged = true;
            saidIntents = mine;
            Log("intents: vr_input.txt intents %s (%s), input_edges %s (%s), crouch_putaway %s (%s)",
                mine.intents ? "on" : "off",
                mine.intents ? "the right stick click's D-pad heal and horse call asked of the game "
                               "by key first, the button only if it says no"
                             : "the D-pad's heal and horse call are their buttons",
                mine.edges ? "on" : "off",
                mine.edges ? "every raw OpenXR press and release logged" : "raw presses counted only",
                mine.putAway ? "on" : "off",
                mine.putAway ? "a crouch with the game's katana drawn but shown sheathed puts it "
                               "away first"
                             : "the crouch is refused while the game has its katana drawn");
            Log("intents: vr_input.txt xy_keep %s (%s), crouch_fast %s (%s), focus_on_input %s (%s)",
                mine.xyKeep ? "on" : "off",
                mine.xyKeep ? "in play the player's X and Y never attack in the game; Y still takes "
                              "a prompt the game shows and the horse"
                            : "X or Y pressed twice with the sword away reaches the game (the old escape)",
                mine.crouchFast ? "on" : "off",
                mine.crouchFast ? "a plain crouch tap is pressed at once from the decision's last image"
                                : "every crouch tap waits for the decision's next image",
                mine.focusOnInput ? "on" : "off",
                mine.focusOnInput ? "controller input brings the game's window to the front when "
                                    "another window has the focus"
                                  : "the focus is never taken");
        }
    }
    if (!logged || next != was) {
        logged = true;
        was = next;
        for (int i = 0; i < da::kSwitches; ++i) {
            Log("direct: %s %s (vr_input.txt %s %s)", da::SwitchName(i),
                next.on[i] ? "is ASKED of the game by key, its button only if it says no"
                           : "is its button only",
                da::SwitchWord(i), next.on[i] ? "on" : "off");
        }
    }
}

// One action's press through the direct ask first (DirectAsk.h Flow), logged; the old button
// is down while this returns true.
bool DirectPress(directask::Action action, directask::Flow* flow, uint32_t* number, uint64_t now) {
    namespace da = directask;
    const da::Answer answer = flow->asking() ? da::Box().Take(action, *number) : da::Answer::None;
    const bool down = flow->Update(now, answer);
    const da::Spec& spec = da::SpecOf(action);
    if (flow->event() == da::Event::TimedOut) {
        Log("direct: %s: no answer from the game in %llu ms: %s instead", spec.name,
            static_cast<unsigned long long>(da::kAnswerMs), spec.button);
    }
    return down;
}

void PlayHorseCall(input::GamepadState* pad) {
    namespace hc = horsecall;
    namespace da = directask;
    static da::Flow flow;
    static uint32_t number = 0;
    static hc::Caller caller;
    static hc::Config config;
    static uint64_t read = 0;
    const uint64_t now = GetTickCount64();
    ReadDirectAsks(now);
    if (read == 0 || now - read >= 2000) {
        read = now;
        float numbers[2] = {};
        int count = 0;
        switches::Stream file(g_exeDir, L"horse_call.txt");
        while (file && count < 2 && file >> numbers[count]) {
            ++count;
        }
        const hc::Config next = hc::Parse(numbers, count);
        static bool logged = false;
        if (!logged || next.on != config.on || next.mouth != config.mouth ||
            next.button != config.button) {
            logged = true;
            Log("horse: the call is %s: a thumb on either thumb rest (or on the stick, without one), "
                "that hand within %.0f cm of the mouth for %llu ms, no grip held and that hand no fist, "
                "presses %s",
                next.on ? "ON" : "off (horse_call.txt 0)", next.mouth,
                static_cast<unsigned long long>(next.dwellMs), hc::ButtonName(next.button));
        }
        config = next;
    }
    hc::Hand hands[2];
    float head[3], headQ[4], mouth[3];
    const bool headKnown = HeadPose(head, headQ);
    if (headKnown) {
        torsogadgets::MouthPoint(head, headQ, mouth);
    }
    for (int side = 0; side < 2; ++side) {
        hands[side].rest = ThumbOnRest(side);
        hands[side].grip = GripHeld(side);
        // The player's own grip and trigger (GripHeld is the pad's: the clap, the seals and the fist
        // gate keep a fist's grip from it): a fist is never a whistle (docs/GESTURES.md).
        hands[side].fist = GripValue(side) >= gestureguard::kFist &&
                           g_triggerValue[side].load(std::memory_order_relaxed) >= gestureguard::kFist;
        float at[3], q[4];
        if (headKnown && g_handPoseValid[side].load(std::memory_order_relaxed) &&
            HandPose(side, at, q)) {
            const float d[3] = {at[0] - mouth[0], at[1] - mouth[1], at[2] - mouth[2]};
            hands[side].mouth = 100.0f * std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        }
    }
    const bool direct = da::On(da::Action::HorseCall);
    // The gesture guard (GestureGuard.h): a jutsu stance or both free fists hold the call off.
    const gestureguard::Owner by = GuardOwner(gestureguard::Gesture::HorseCall, -1, now);
    const bool called = caller.Update(config, hands, now, by != gestureguard::Owner::Count);
    if (caller.refused()) {
        GuardReport(gestureguard::Gesture::HorseCall, by, -1, now,
                    "a thumb on its rest at the mouth: no call until that pose is left");
    }
    if (called) {
        Log("horse: %s thumb on %s at the mouth (%.0f cm), held %llu ms: the call, %s",
            caller.side() == 0 ? "left" : "right",
            ThumbOnStick(caller.side()) ? "the stick (no thumb rest)" : "the rest", hands[caller.side()].mouth,
            static_cast<unsigned long long>(config.dwellMs),
            direct ? "asked of the game by key (vr_input.txt horse_call_direct)"
                   : hc::ButtonName(config.button));
        GuardLetThrough(gestureguard::Gesture::HorseCall, -1, now);
        PulseHand(caller.side(), 0.4f, 60000000);
        if (direct && flow.Start(true, now, hc::kPressMs)) {
            number = da::Box().Post(da::Action::HorseCall);
        }
    }
    // The direct way: the button only once the game said no (DirectAsk.h).
    if (direct || flow.busy() ? DirectPress(da::Action::HorseCall, &flow, &number, now)
                              : caller.Pressed(now)) {
        switch (config.button) {
            case hc::Button::Up: pad->dpadUp = true; break;
            case hc::Button::Down: pad->dpadDown = true; break;
            case hc::Button::Left: pad->dpadLeft = true; break;
            case hc::Button::Right: pad->dpadRight = true; break;
        }
    }
    // The whistle has the hands while it counts, is pressed or is still held after its call: the
    // clap and the seals wait (GestureGuard.h).
    uint8_t whistle = caller.whistling();
    if (caller.Pressed(now)) whistle |= gestureguard::HandBit(caller.side());
    g_gestureGuard.Note(gestureguard::Owner::Whistle, whistle, now);
}

// The way to the game's map (MapScroll.h MapOpener): START, then LB to the game menu's Map tab.
// Asked by the scroll's take, the thumb's rest at the quiver and the VR menu's Map row
// (AskGameMap); one at a time, the latest ask winning. The input thread, every tick (whatever
// map_scroll.txt says: the VR menu's Map row asks too).
mapscroll::MapOpener g_mapOpener;
bool g_mapOpened = false;  // the latest open was the scroll's or the rest's (its let-go closes it)

int GameScreensUp() {
    int count = 0;
    return gamemenu::MenuScreens(&count) ? count : -1;
}

void BeginGameMap(const char* who, uint64_t now) {
    g_mapOpener.Begin(now);
    input::PressStart(input::PressWho::MapScroll);
    Log("map: %s: START (the game menu), then LB to its Map tab until the map's screen (%d WorldMap) "
        "is up, %d at most %llu ms apart (BACK is the game's Focus, the focused hearing: not the map)",
        who, mapscroll::kWorldMapScreen, mapscroll::kMaxSteps,
        static_cast<unsigned long long>(mapscroll::kStepMs));
}

void StepGameMap(uint64_t now) {
    namespace ms = mapscroll;
    if (const char* asked = g_mapAsk.exchange(nullptr, std::memory_order_acq_rel)) {
        const int up = GameScreensUp();
        if (up > 0) {
            Log("map: %s: a game screen is up already (%d): nothing pressed", asked, up);
        } else {
            g_mapOpened = false;
            BeginGameMap(asked, now);
        }
    }
    if (!g_mapOpener.Busy()) {
        g_mapOpening.store(false, std::memory_order_relaxed);
        return;
    }
    ms::OpenerIn in;
    in.now = now;
    in.screensUp = GameScreensUp();
    in.mapUp = in.screensUp > 0 && gamemenu::ScreenUp(ms::kWorldMapScreen);
    const ms::OpenerOut out = g_mapOpener.Update(in);
    if (out.pressLb) {
        input::HoldLeftShoulder(120, input::PressWho::MapScroll);
    }
    if (out.pressB) {
        input::PressB(input::PressWho::MapScroll);
    }
    if (out.event != ms::OpenerEvent::None) {
        Log("map: %s (%llu ms after START, %d LB so far; the game's screens up: %d, -1 not read)%s",
            ms::OpenerEventName(out.event), static_cast<unsigned long long>(out.ms), out.steps,
            in.screensUp,
            out.pressLb && input::NoGameBlock() ? " (no_katana.txt keeps LB from the game: the tab may not move)"
                                                : "");
    }
    g_mapOpening.store(g_mapOpener.Walking(), std::memory_order_relaxed);
}

// map_scroll.txt (MapScroll.h): the scroll on the right forearm, taken with the left grip, opens
// the game's map and closes it when let go; or (`quiver`) the right thumb alone on its rest at
// the quiver opens it. Before the gadgets: true while the left grip is the scroll's, so it is
// neither LB nor a gadget's take.
bool PlayMapScroll(input::GamepadState* pad, const bool grips[2], const SwordState& sword) {
    namespace ms = mapscroll;
    static ms::Grab grab;
    static ms::RestBeat beat;
    static int lastMode = -1;
    const uint64_t now = GetTickCount64();
    StepGameMap(now);
    const auto mode = static_cast<ms::Mode>(g_mapScrollMode.load(std::memory_order_relaxed));
    if (static_cast<int>(mode) != lastMode) {
        Log("map scroll: map_scroll.txt %s%s", ms::ModeName(mode),
            mode == ms::Mode::Hip ? ": the scroll on the right side, above the smoke bomb; the right grip on "
                                    "it opens the map, letting go closes it"
            : mode == ms::Mode::Forearm ? ": the scroll on the right forearm; the left grip on it "
                                        "opens the map, letting go closes it"
            : mode == ms::Mode::Quiver ? ": the right thumb alone on its rest at the quiver, "
                                         "0.3 s, opens the map (again: closes it); any trigger, "
                                         "grip or button cancels"
                                       : "");
        lastMode = static_cast<int>(mode);
        grab.Reset();
        beat.Reset();
        g_mapOpened = false;
        g_mapScrollHeld.store(false, std::memory_order_relaxed);
    }
    int up = -1;
    const auto press = [&](ms::MapPress p, const char* why) {
        if (p == ms::MapPress::Map) {
            g_mapOpened = true;
            BeginGameMap(why, now);
        } else if (p == ms::MapPress::B) {
            g_mapOpener.Reset();
            input::PressB(input::PressWho::MapScroll);
        }
        Log("map scroll: %s: %s (the game's screens up: %d, -1 not read)", why,
            ms::MapPressName(p), up);
    };
    if (ms::Worn(mode)) {
        const int side = ms::TakingHand(mode);
        ms::GrabInput in;
        in.grip = grips[side];
        const uint64_t tick = g_mapScrollTick.load(std::memory_order_relaxed);
        if (tick != 0 && now - tick <= 200) {
            in.distance = g_mapScrollCm.load(std::memory_order_relaxed);
            in.gadgetCm = g_mapScrollGadgetCm.load(std::memory_order_relaxed);
        }
        const uint64_t bowTick = g_bowGripTick.load(std::memory_order_relaxed);
        in.busy = (side == 0 && sword.known && sword.scabbard) || (bowTick != 0 && now - bowTick <= 200) ||
                  g_gadgetHeld[side].load(std::memory_order_relaxed) !=
                      static_cast<int>(torsogadgets::Item::None);
        // The take waits kTakeDwellMs with the grip held, and the gesture guard (GestureGuard.h)
        // holds it off during a jutsu stance or both free fists (Ibuki's chamber at the ribs took
        // it in bout 380): docs/GESTURES.md.
        in.now = now;
        in.dwellMs = ms::kTakeDwellMs;
        const gestureguard::Owner by = grab.held() ? gestureguard::Owner::Count
                                                   : GuardOwner(gestureguard::Gesture::MapScroll, side, now);
        in.heldOff = by != gestureguard::Owner::Count;
        static bool wasNear = false;
        static bool wasPending = false;
        const ms::GrabOutput out = grab.Update(in);
        if (out.nearby && !wasNear) {
            PulseHand(side, 0.15f, 12000000);
        }
        wasNear = out.nearby;
        if (out.refused) {
            if (in.heldOff) {
                GuardReport(gestureguard::Gesture::MapScroll, by, side, now,
                            side == 0 ? "the left grip closed on the scroll: no map until it opens"
                                      : "the right grip closed on the scroll: no map until it opens");
            } else {
                Log("map scroll: the take refused within its %llu ms wait: the hand became busy (a "
                    "weapon, the bow or a gadget)",
                    static_cast<unsigned long long>(ms::kTakeDwellMs));
            }
        } else if (wasPending && !out.pending && !out.took) {
            Log("map scroll: the grip opened within the take's %llu ms wait: no map (a fist's grip kept "
                "from the game, or a tap)",
                static_cast<unsigned long long>(ms::kTakeDwellMs));
        }
        wasPending = out.pending;
        if (out.took) {
            PulseHand(side, 0.55f, 35000000);
            up = GameScreensUp();
            press(ms::OnTake(up), side == 0 ? "the left grip took the scroll" : "the right grip took the scroll");
            GuardLetThrough(gestureguard::Gesture::MapScroll, side, now);
        }
        if (out.letGo) {
            PulseHand(side, 0.3f, 20000000);
            up = GameScreensUp();
            const bool opened = g_mapOpened;
            g_mapOpened = false;
            const ms::MapPress p = g_mapOpener.LetGo(now, up, opened);
            if (p == ms::MapPress::None && g_mapOpener.Busy()) {
                Log("map scroll: the scroll put back before the game menu came: B once it comes "
                    "(%llu ms at most)",
                    static_cast<unsigned long long>(ms::kMenuWaitMs));
            } else {
                press(p, "the scroll put back");
            }
        }
        g_mapScrollHeld.store(out.held, std::memory_order_relaxed);
        if (out.held || out.letGo || out.kept) {
            // The scroll's grip (or one waiting on it, or refused until it opens), not LB or RB.
            (side == 0 ? pad->leftShoulder : pad->rightShoulder) = false;
        }
        return out.held || out.letGo || out.kept;
    }
    g_mapScrollHeld.store(false, std::memory_order_relaxed);
    if (mode == ms::Mode::Quiver) {
        ms::RestInput in;
        in.now = now;
        {
            std::lock_guard lock(g_vrBowMutex);
            in.inZone = g_bowReachTick != 0 && now - g_bowReachTick <= BowReachFreshMs() &&
                        g_bowReach.quiver.in && !g_bowReach.quiverInFront;
        }
        in.rest = ThumbDown(1);  // the thumb rest, or the stick without one (ThumbSense.h)
        const XrPath hand = g_handPaths[1];
        in.trigger = FloatState(g_triggerAction, hand) > 0.1f;
        in.grip = grips[1] || FloatState(g_gripAction, hand) > 0.15f;
        in.buttons = BoolState(g_aAction, hand) || BoolState(g_bAction, hand) ||
                     BoolState(g_rightStickClickAction, hand);
        const ms::RestOutput out = beat.Update(in);
        if (out.cancelled) {
            Log("map scroll: the thumb rest's count at the quiver cancelled (a trigger, grip or "
                "button)");
        }
        if (out.fire) {
            PulseHand(1, 0.4f, 40000000);
            up = GameScreensUp();
            press(ms::OnRest(up), "the right thumb rested at the quiver");
        }
    }
    return false;
}

// The focus grip (FocusGrip.h; map_scroll.txt focus_grip, on with no file): a free hand closing
// its grip at either ear taps the game's focus (BACK: the focused hearing); letting go taps it
// again (focus_end tap). After the bow and the scroll, before the gadgets. `inPlay`: play, no
// menu, VR menu or scene. Returns which grips are the focus's now (kept from the game's LB and RB
// and from the mod's grabs).
void PlayFocusGrip(input::GamepadState* pad, const bool grips[2], const SwordState& sword, bool inPlay,
                   bool keep[2]) {
    namespace fg = focusgrip;
    static fg::Grip machine;
    static bool wasOn = true;
    static uint64_t heldLogged = 0;
    keep[0] = keep[1] = false;
    const uint64_t now = GetTickCount64();
    const bool on = g_focusGripOn.load(std::memory_order_relaxed);
    if (on != wasOn) {
        Log("focus grip: map_scroll.txt focus_grip %s", on ? "on: a free hand closing its grip at either ear "
                                                             "taps the game's focus (the focused hearing)"
                                                           : "off");
        wasOn = on;
    }
    fg::Input in;
    in.now = now;
    in.on = on;
    in.grip[0] = grips[0];
    in.grip[1] = grips[1];
    float head[3], headQ[4];
    const bool headKnown = HeadPose(head, headQ);
    bool empty[2] = {}, fresh = false;
    {
        std::lock_guard lock(g_fistGateMutex);
        empty[0] = g_fistGateEmpty[0];
        empty[1] = g_fistGateEmpty[1];
        fresh = g_fistGateFeedTick != 0 && now - g_fistGateFeedTick <= 300;
    }
    in.inPlay = inPlay && fresh;
    const char* busyWhy[2] = {nullptr, nullptr};
    gestureguard::Owner guardBy[2] = {gestureguard::Owner::Count, gestureguard::Owner::Count};
    const uint64_t bowTick = g_bowGripTick.load(std::memory_order_relaxed);
    const bool bowTook = bowTick != 0 && now - bowTick <= 200;
    const bool swordOut = sword.known && !sword.stored;
    for (int side = 0; side < 2; ++side) {
        float grip[3];
        if (headKnown && RawHandPose(side, grip)) {
            in.zone[side] = fg::Measure(head, headQ, grip);
        }
        if (side == 0 && bowTook) {
            busyWhy[side] = "the bow took it (its spot over the left shoulder, at the side of the head)";
        } else if (side == mapscroll::TakingHand(static_cast<mapscroll::Mode>(g_mapScrollMode.load(std::memory_order_relaxed))) && g_mapScrollHeld.load(std::memory_order_relaxed)) {
            busyWhy[side] = "it holds the map scroll";
        } else if (g_gadgetHeld[side].load(std::memory_order_relaxed) !=
                   static_cast<int>(torsogadgets::Item::None)) {
            busyWhy[side] = "it holds a gadget";
        } else if (!empty[side]) {
            busyWhy[side] = "it holds something (a weapon, a scabbard, the bow, a gadget or the reins)";
        } else if (side == 0 && swordOut) {
            busyWhy[side] = "the sword is out: the left grip is its guard";
        } else if ((guardBy[side] = GuardOwner(gestureguard::Gesture::FocusGrip, side, now)) !=
                   gestureguard::Owner::Count) {
            busyWhy[side] = "the gesture guard: a jutsu stance or both free fists hold the hands (or just did)";
        }
        in.busy[side] = busyWhy[side] != nullptr;
    }
    const fg::Output out = machine.Update(in);
    if (out.refused >= 0 && out.why == fg::Refusal::Busy && guardBy[out.refused] != gestureguard::Owner::Count) {
        GuardReport(gestureguard::Gesture::FocusGrip, guardBy[out.refused], out.refused, now,
                    "a grip closed at the ear: no focus");
    }
    const char* const kHand[2] = {"left", "right"};
    const char* const kEar[2] = {"left", "right"};
    const auto where = [&](int side, char* text, size_t size) {
        const fg::Zone& z = in.zone[side];
        std::snprintf(text, size, "the %s ear, %.0f cm from it (%.0f out, %.0f up, %.0f back)",
                      z.ear >= 0 ? kEar[z.ear] : "?", z.cm, z.out, z.up, z.back);
    };
    char text[128];
    if (out.start >= 0) {
        input::PressBack(input::PressWho::FocusGrip);
        PulseHand(out.start, 0.25f, 15000000);
        heldLogged = now;
        where(out.start, text, sizeof(text));
        Log("focus grip: the %s grip closed at %s: BACK tapped (the game's Focus: the focused hearing "
            "starts; focus_end %s)",
            kHand[out.start], text,
            mapscroll::FocusEndName(static_cast<mapscroll::FocusEnd>(g_focusEnd.load(std::memory_order_relaxed))));
    }
    if (out.end >= 0) {
        const auto end = static_cast<mapscroll::FocusEnd>(g_focusEnd.load(std::memory_order_relaxed));
        const int up = GameScreensUp();
        const bool tap = fg::TapsAtEnd(end, up);
        if (tap) {
            input::PressBack(input::PressWho::FocusGrip);
        }
        Log("focus grip: the %s grip let go after %.1f s%s: %s (the game's screens up: %d, -1 not read)",
            kHand[out.end], static_cast<double>(out.heldMs) / 1000.0, on ? "" : " (focus_grip turned off)",
            tap ? "BACK tapped again (the game's focus ends)"
            : end == mapscroll::FocusEnd::Release ? "nothing pressed (focus_end release: the game's focus ends "
                                                    "on its own)"
                                                  : "nothing pressed (a game screen is up: BACK there is the "
                                                    "menu's own)",
            up);
    }
    if (out.refused >= 0) {
        where(out.refused, text, sizeof(text));
        Log("focus grip: the %s grip closed at %s: no focus (%s)", kHand[out.refused], text,
            out.why == fg::Refusal::NotInPlay ? "not in play: a menu, a scene, or the hands not known"
            : out.why == fg::Refusal::LeftEar ? "the right ear only, for now (the owner, 2026-12-16)"
            : busyWhy[out.refused]            ? busyWhy[out.refused]
                                              : "the hand is busy");
    }
    if (out.hand >= 0 && out.start < 0 && now - heldLogged >= 10000) {
        heldLogged = now;
        where(out.hand, text, sizeof(text));
        Log("focus grip: still held by the %s grip (%s)", kHand[out.hand], text);
    }
    g_focusHand.store(out.hand, std::memory_order_relaxed);
    for (int side = 0; side < 2; ++side) {
        keep[side] = out.keep[side];
        if (keep[side] || out.end == side) {
            // The focus's grip, not LB or RB.
            if (side == 0) {
                pad->leftShoulder = false;
            } else {
                pad->rightShoulder = false;
            }
        }
    }
}

void PlayGadgets(input::GamepadState* pad, const bool grips[2], const SwordState& sword) {
    namespace tg = torsogadgets;
    static tg::Gadgets machine;
    static bool wasOn = false;
    static bool wasRB = false;
    static uint64_t heldBack[2] = {};  // when a trigger press held back from the game began
    const uint64_t now = GetTickCount64();
    tg::Config config;
    tg::Input in;
    {
        std::lock_guard lock(g_gadgetMutex);
        config = g_gadgetConfig;
        if (g_gadgetReachTick != 0 && now - g_gadgetReachTick <= 200) {
            in.reach = g_gadgetReach;
        }
    }
    // multi_hold.txt (MultiHold.h): the kunai of a volley thrown one after another (kunai_volley 0),
    // each let go when its time comes.
    struct Staggered {
        camera::GadgetRelease release;
        uint64_t due = 0;
    };
    constexpr int kMostStaggered = 8;
    static Staggered staggered[kMostStaggered];
    static int staggeredCount = 0;
    for (int i = 0; i < staggeredCount;) {
        if (now < staggered[i].due) {
            ++i;
            continue;
        }
        camera::GadgetRelease release = staggered[i].release;
        LARGE_INTEGER qpc{};
        QueryPerformanceCounter(&qpc);
        release.qpc = qpc.QuadPart;
        release.tick = now;
        camera::ReleaseGadget(release);
        Log("multi-hold: kunai %d of %d let go %llu ms after the first (kunai_volley 0)", release.index + 1,
            release.count, static_cast<unsigned long long>(now - staggered[i].release.tick));
        for (int j = i + 1; j < staggeredCount; ++j) staggered[j - 1] = staggered[j];
        --staggeredCount;
    }
    if (!config.on) {
        if (wasOn) {
            machine = tg::Gadgets();
            wasRB = false;
            heldBack[0] = heldBack[1] = 0;
        }
        g_multiKunai[0].store(0, std::memory_order_relaxed);
        g_multiKunai[1].store(0, std::memory_order_relaxed);
        g_gadgetGrip[0].store(false, std::memory_order_relaxed);
        g_gadgetGrip[1].store(false, std::memory_order_relaxed);
        g_gadgetHeld[0].store(static_cast<int>(tg::Item::None), std::memory_order_relaxed);
        g_gadgetHeld[1].store(static_cast<int>(tg::Item::None), std::memory_order_relaxed);
        wasOn = false;
        return;
    }
    wasOn = true;
    bool arrowInHand = false;
    {
        std::lock_guard lock(g_vrBowMutex);
        if (g_vrBowConfig.on && g_vrBowConfig.grips && g_bowReachTick != 0 &&
            now - g_bowReachTick <= BowReachFreshMs()) {
            // Not a grip in front of him, nor the right hand at the hilt (BowGrips.h): the bow
            // and the quiver would not take it, so a gadget there may.
            in.bowPlace[0] = g_bowReach.bow.in && !g_bowReach.bowInFront;
            // The quiver comes first, unless the hand is nearer the gourd ("nearest wins").
            in.bowPlace[1] = g_bowReach.quiver.in && !g_bowReach.quiverInFront &&
                             !g_bowReach.hiltFirst &&
                             !(in.reach.known &&
                               tg::GourdFirst(in.reach.distance[1][static_cast<int>(tg::Item::Gourd)],
                                              QuiverCm(g_bowReach.quiver), config.reach));
        }
        // The bow has RT (PlayBow already set it on the pad): held or drawn with the grips,
        // up with LT with the triggers. Otherwise the pad's RT is still the player's own.
        in.bowTrigger[1] = g_vrBowDrawTick != 0 && now - g_vrBowDrawTick <= 200 &&
                           (g_vrBowDraw.bow || g_vrBowDraw.holdRT);
        arrowInHand = g_vrBowDrawTick != 0 && now - g_vrBowDrawTick <= 200 && g_vrBowDraw.arrow;
    }
    in.trigger[0] = pad->leftTrigger;
    in.trigger[1] = pad->rightTrigger;
    const uint64_t bowTick = g_bowGripTick.load(std::memory_order_relaxed);
    in.bowHeld = bowTick != 0 && now - bowTick <= 200;
    in.bowTrigger[0] = in.bowHeld;  // the bow in the left hand keeps LT (its grips use it)
    for (int side = 0; side < 2; ++side) {
        in.reach.busy[side] = in.reach.busy[side] ||
                              (sword.known && (side == 0 ? sword.scabbard : sword.handle));
        in.hand[side].grip = grips[side];
        float q[4];
        in.hand[side].tracked = g_handPoseValid[side].load(std::memory_order_relaxed) &&
                                HandPose(side, in.hand[side].position, q);
    }
    float head[3], headQ[4];
    if (HeadPose(head, headQ)) {
        in.mouthKnown = true;
        tg::MouthPoint(head, headQ, in.mouth);
        const float forward[3] = {0.0f, 0.0f, -1.0f};
        tg::Rotate(headQ, forward, in.viewForward);
    }
    in.now = now;
    // None left: not taken (the pose thread also leaves its place out of the reach).
    for (int i = 0; i < tg::kItems; ++i) {
        in.count[i] = camera::GadgetCount(i);
    }
    // Too little Ki for one beside what the hands hold (GadgetKi.h): it is there, but not taken.
    const bool kiPays = gadgetki::Active();
    const int arrows = g_multiArrows[1].load(std::memory_order_relaxed);
    const float arrowsKi = arrowInHand ? gadgetki::Price(ki::Ability::Arrow, arrows > 1 ? arrows : 1) : 0.0f;
    const float handsKi = arrowsKi + GadgetsInHandsKi(-1);
    for (int i = 0; kiPays && i < tg::kItems; ++i) {
        const tg::Item item = tg::kPlaces[i].item;
        in.unpaid[i] = tg::QuickFireAmmo(item) >= 0 && !gadgetki::CanPay(gadgetki::OfItem(item), handsKi);
    }
    in.quickFire = camera::QuickFireTool(-1);  // -2 when it cannot be read: RB at once
    // The owner, 2026-12-06: "All gadgets need to be dejanked and release/trigger when you let
    // go of the grip button." A throw is made at the hand on the game's next frame (the camera
    // update, CameraProbe.cpp ThrowReleasedGadgets) instead of waiting for the quick-fire tool
    // (150 ms, never taken), RB (90 ms) and the game's throw animation (620 to 890 ms).
    in.direct = camera::DirectThrowReady();
    // The throws in the order they were made, each waiting for its RB (out.press).
    static GadgetThrow pending[3];
    static int pendingCount = 0;
    {
        // A direct throw the game made nothing for: the old way after all.
        camera::GadgetRelease back;
        while (camera::TakeGadgetFallback(&back)) {
            machine.Fallback(back.ammo);
            if (pendingCount < 3) {
                GadgetThrow& next = pending[pendingCount++];
                next.item = static_cast<tg::Item>(back.item);
                next.ammo = back.ammo;
                next.speed = back.speed;
                for (int i = 0; i < 3; ++i) {
                    next.dir[i] = back.dir[i];
                }
            }
            if (kiPays) {
                camera::TopUpGadget(back.item);  // the game's own throw needs one to throw
            }
            Log("gadgets: the %s was not made at the hand: thrown the old way (its tool, then RB)",
                tg::Noun(static_cast<tg::Item>(back.item)));
        }
    }
    const tg::Output out = machine.Update(config, in);
    for (int side = 0; side < 2; ++side) {
        g_gadgetGrip[side].store(grips[side] && machine.taken(side), std::memory_order_relaxed);
        g_gadgetHeld[side].store(static_cast<int>(machine.held(side)), std::memory_order_relaxed);
    }
    // multi_hold.txt (MultiHold.h): with a kunai held at the forearm, each press of that hand's
    // trigger adds one more, up to kunai_max and what the player has; that trigger is kept from
    // the game there. Ended on the let-go, with how many were held (the throw below).
    const multihold::Config multi = camera::MultiHoldConfig();
    static multihold::Counter kunaiCount[2];
    static uint32_t volleys = 0;
    multihold::Output more[2];
    for (int side = 0; side < 2; ++side) {
        multihold::Input mi;
        mi.holding = multi.on && machine.held(side) == tg::Item::Kunai;
        const float sourceCm = camera::KunaiSourceCm(side);
        mi.atSource = mi.holding &&
                      multihold::AtSource(sourceCm, tg::ItemReach(config, tg::Item::Kunai), multi.sourceShare);
        mi.trigger = g_handPaths[side] != XR_NULL_PATH ? FloatState(g_triggerAction, g_handPaths[side]) : 0.0f;
        mi.most = multi.kunaiMax;
        const float besideKi = arrowsKi + GadgetsInHandsKi(side);
        mi.stock = !mi.holding ? -1
                   : kiPays    ? gadgetki::HowMany(ki::Ability::Kunai, besideKi)
                               : camera::HoldStock(multihold::Kind::Kunai);
        more[side] = kunaiCount[side].Update(mi);
        g_multiKunai[side].store(more[side].count, std::memory_order_relaxed);
        if (more[side].keepTrigger) {
            (side == 0 ? pad->leftTrigger : pad->rightTrigger) = 0.0f;
        }
        const char* grip = side == 0 ? "LG" : "RG";
        const char* trigger = side == 0 ? "LT" : "RT";
        switch (more[side].event) {
            case multihold::Event::Added:
                Log("multi-hold: %s at the kunai (%.0f cm): %s added one, %d held (at most %d: kunai_max %d, "
                    "the player has %d, -1 not counted)",
                    grip, sourceCm, trigger, more[side].count, more[side].limit, multi.kunaiMax, mi.stock);
                PulseHand(side, 0.35f, 18000000);
                break;
            case multihold::Event::Full:
                Log("multi-hold: %s at the kunai: %s pressed with %d held, the most (kunai_max %d)", grip, trigger,
                    more[side].count, multi.kunaiMax);
                PulseHand(side, 0.15f, 40000000);
                break;
            case multihold::Event::NoStock:
                Log("multi-hold: %s at the kunai: %s pressed with %d held, all the player has (%d)", grip,
                    trigger, more[side].count, mi.stock);
                if (kiPays) {
                    gadgetki::Refuse(ki::Ability::Kunai, "as one more was asked for at the forearm",
                                     besideKi + gadgetki::Price(ki::Ability::Kunai, more[side].count));
                    break;
                }
                PulseHand(side, 0.25f, 150000000);
                break;
            default:
                break;
        }
    }
    // A throw waits for its tool: ask the game for it (its saved choice; the game makes it
    // his tool on its next frame), once on the first update and again if it changes. The
    // player's own choice is put back after the throw (keeper, below).
    static int asked = -1;
    static tg::ChoiceKeeper keeper;
    static uint64_t lastPress = 0;
    if (out.select >= 0 && out.select != asked) {
        const int choice = camera::QuickFireChoice(-1);
        keeper.Asked(choice, out.select, now);
        const int was = camera::QuickFireTool(out.select);
        Log("gadgets: asked the game for %s (%d) before RB; its tool was %s (%d), its saved "
            "choice %s (%d)%s",
            tg::AmmoName(out.select), out.select, tg::AmmoName(was), was,
            tg::AmmoName(choice), choice,
            keeper.active() ? "" : " (nothing to put back after the throw)");
    } else if (out.select >= 0) {
        camera::QuickFireTool(out.select);
    }
    asked = out.select;
    bool putBack[2] = {};  // multi_hold.txt: kunai held together let go with no throw
    int heldTogether[2] = {1, 1};
    for (int side = 0; side < 2; ++side) {
        const tg::HandOutput& hand = out.hand[side];
        const int n = hand.item == tg::Item::Kunai && more[side].event == multihold::Event::Ended
                          ? more[side].ended
                          : 1;
        heldTogether[side] = n;
        if (hand.event == tg::Event::Dropped && n >= 2) {
            // multi_hold.txt: all of them back on the forearm, none spent (nothing was).
            putBack[side] = true;
            continue;
        }
        if (hand.event == tg::Event::Thrown && hand.direct && n >= 2) {
            // multi_hold.txt: the volley, each made at the hand on the game's next frame: all at
            // once fanned about the throw's line (kunai_fan_deg), or one after another along it.
            const uint32_t volley = ++volleys == 0 ? ++volleys : volleys;
            const float roomUp[3] = {0.0f, 1.0f, 0.0f};
            LARGE_INTEGER qpc{};
            QueryPerformanceCounter(&qpc);
            for (int i = 0; i < n; ++i) {
                camera::GadgetRelease release;
                release.item = static_cast<int>(hand.item);
                release.side = side;
                release.ammo = tg::QuickFireAmmo(hand.item);
                release.speed = hand.speed;
                release.tracked = hand.tracked;
                release.volley = volley;
                release.index = i;
                release.count = n;
                release.qpc = qpc.QuadPart;
                release.tick = now;
                std::memcpy(release.dir, hand.dir, sizeof(release.dir));
                if (multi.volley) {
                    // Each on the side of the hand it was held on (MultiHold.h VolleyOffset).
                    multihold::FanDir(hand.dir, roomUp, multihold::VolleyOffset(i, n, multi.kunaiFanDeg, side),
                                      release.dir);
                    camera::ReleaseGadget(release);
                } else if (i == 0) {
                    camera::ReleaseGadget(release);
                } else if (staggeredCount < kMostStaggered) {
                    staggered[staggeredCount].release = release;
                    staggered[staggeredCount].due = now + static_cast<uint64_t>(multi.gapMs) * static_cast<uint64_t>(i);
                    ++staggeredCount;
                }
            }
            Log("multi-hold: %s threw %d kunai held together at %.1f m/s: %s (volley %u)",
                side == 0 ? "LG" : "RG", n, hand.speed,
                multi.volley ? (side == 1 ? "all at once, fanned about the throw's line, the index's to the left"
                                          : "all at once, fanned about the throw's line, the index's to the right")
                             : "one after another along it",
                volley);
            continue;
        }
        if ((hand.event == tg::Event::Thrown && hand.direct) || hand.event == tg::Event::Dropped) {
            // Made at the hand on the game's next frame (its line and speed from now); a kunai
            // let go slowly drops there (KunaiArc.h).
            camera::GadgetRelease release;
            release.item = static_cast<int>(hand.item);
            release.side = side;
            release.ammo = tg::QuickFireAmmo(hand.item);
            release.speed = hand.speed;
            release.drop = hand.event == tg::Event::Dropped;
            release.tracked = hand.tracked;
            for (int i = 0; i < 3; ++i) {
                release.dir[i] = hand.dir[i];
            }
            LARGE_INTEGER qpc{};
            QueryPerformanceCounter(&qpc);
            release.qpc = qpc.QuadPart;
            release.tick = now;
            camera::ReleaseGadget(release);
        } else if (hand.event == tg::Event::Thrown && pendingCount < 3) {
            if (kiPays) {
                camera::TopUpGadget(static_cast<int>(hand.item));  // the game's own throw needs one
            }
            if (n >= 2) {
                Log("multi-hold: %d kunai held together, but the direct throw is not ready: one thrown the "
                    "old way (its tool, then RB), %d put back (none spent)", n, n - 1);
            }
            GadgetThrow& next = pending[pendingCount++];
            next.item = hand.item;
            next.ammo = tg::QuickFireAmmo(hand.item);
            next.speed = hand.speed;
            for (int i = 0; i < 3; ++i) {
                next.dir[i] = hand.dir[i];
            }
        }
    }
    if (out.press != tg::Press::None) {
        GadgetThrow done;
        if (pendingCount > 0) {
            done = pending[0];
            for (int i = 1; i < pendingCount; ++i) {
                pending[i - 1] = pending[i];
            }
            --pendingCount;
        }
        done.tick = now;
        {
            std::lock_guard lock(g_gadgetMutex);
            g_gadgetThrow = done;
        }
        g_gadgetPressItem.store(static_cast<int>(done.item), std::memory_order_relaxed);
        g_gadgetPressTick.store(now, std::memory_order_release);
        lastPress = now;
        keeper.Pressed(now);
        const int tool = camera::QuickFireTool(-1);
        Log("gadgets: RB pressed for the %s's throw after %llu ms: %s (the game's tool %s, %d)",
            tg::Noun(done.item), static_cast<unsigned long long>(out.waited),
            tg::PressName(out.press), tg::AmmoName(tool), tool);
    }
    // The player's own quick-fire choice back after the throw. Left as the thrown tool, the
    // right grip that takes nothing (plain RB) threw it again: in bout 103 the smoke bomb fell
    // at Jin's feet nine times that way, and that was the smoke seen at Jin.
    if (keeper.active()) {
        if (lastPress != 0 && camera::GadgetLaunchFound() == lastPress) {
            keeper.Launched(now);
        }
        int back = -1;
        const int mine = keeper.mine();
        const bool busy = out.select >= 0 || out.rb || pendingCount > 0;
        switch (keeper.Update(busy, camera::QuickFireChoice(-1), now, &back)) {
            case tg::ChoiceKeeper::Step::PutBack: {
                const int was = camera::QuickFireChoice(back);
                Log("gadgets: the game's quick-fire choice put back to %s (%d), the player's "
                    "own, after the throw (it was %s, %d), not the %s left as the game's "
                    "choice (an empty grip is no RB any more: SwordButtons.h)",
                    tg::AmmoName(back), back, tg::AmmoName(was), was, tg::AmmoName(mine));
                break;
            }
            case tg::ChoiceKeeper::Step::Theirs:
                Log("gadgets: the game's quick-fire choice changed after the throw (not %s "
                    "any more): left as it is, the player's own %s (%d) not put back",
                    tg::AmmoName(mine), tg::AmmoName(keeper.own()), keeper.own());
                break;
            case tg::ChoiceKeeper::Step::None:
                break;
        }
    }

    g_gadgetsBusy.store(out.select >= 0 || out.rb || pendingCount > 0 || keeper.active(),
                        std::memory_order_relaxed);
    if (out.hand[0].take) {
        pad->leftShoulder = false;
    }
    if (out.hand[1].take) {
        pad->rightShoulder = false;
    }
    if (out.rb) {
        pad->rightShoulder = true;
    }
    // The gourd pressed at the mouth: with under one Resolve the readout says the heal is refused
    // (game/ResolveHud.h; the game's own pips are off the HUD with game_hud.txt health).
    // While Ki pays for the drink (GadgetKi.h) its Resolve does not count: too little Ki is said as
    // the gourd comes to the mouth, and its trigger there asks nothing of the game.
    static bool dry = false;  // the last press was refused
    for (int side = 0; side < 2; ++side) {
        const tg::HandOutput& hand = out.hand[side];
        const bool pressed = hand.event == tg::Event::Drank && hand.pressed;
        if (pressed && !kiPays) infiniteresolve::NoteHealAsked();
        if (!pressed && hand.event != tg::Event::AtMouth) continue;
        const bool paid = !kiPays || gadgetki::CanPay(ki::Ability::Gourd, handsKi);
        if (pressed) dry = !paid;
        if (!paid) {
            gadgetki::Refuse(ki::Ability::Gourd,
                             pressed ? "as its trigger was pressed at the mouth" : "as it came to the mouth", handsKi);
        }
    }
    // vr_input.txt `heal_direct` (on by default, DirectAsk.h): the heal asked of the game by key
    // as the gourd is pressed at the mouth; its D-pad button only if the game says no.
    bool heal = out.heal && !dry;
    {
        namespace da = directask;
        static da::Flow flow;
        static uint32_t number = 0;
        const bool direct = da::On(da::Action::Heal);
        if (direct) {
            for (int side = 0; side < 2; ++side) {
                if (out.hand[side].event == tg::Event::Drank && out.hand[side].pressed && !dry &&
                    !flow.asking() && flow.Start(true, now, config.healMs)) {
                    number = da::Box().Post(da::Action::Heal);
                }
            }
        }
        if (direct || flow.busy()) {
            heal = DirectPress(da::Action::Heal, &flow, &number, now);
        }
    }
    if (heal) {
        switch (config.heal) {
            case tg::HealButton::Up: pad->dpadUp = true; break;
            case tg::HealButton::Down: pad->dpadDown = true; break;
            case tg::HealButton::Left: pad->dpadLeft = true; break;
            case tg::HealButton::Right: pad->dpadRight = true; break;
        }
    }
    // A hand's trigger is its gourd's at the mouth: the game gets none (no attack, aim or draw).
    if (out.keepTrigger[0]) {
        pad->leftTrigger = 0.0f;
    }
    if (out.keepTrigger[1]) {
        pad->rightTrigger = 0.0f;
    }
    if (out.rb != wasRB) {
        Log("gadgets: RB %s", out.rb ? "down for the throw" : "up");
        wasRB = out.rb;
    }

    for (int side = 0; side < 2; ++side) {
        const tg::HandOutput& hand = out.hand[side];
        const char* grip = side == 0 ? "LG" : "RG";
        const int index = static_cast<int>(hand.item);
        const char* where = index >= 0 && index < tg::kItems ? tg::kPlaces[index].where : "";
        switch (hand.event) {
            case tg::Event::Near:
                Log("gadgets: %s near the %s (%.0f cm from its place %s)", grip,
                    tg::Noun(hand.item), hand.distance, where);
                PulseHand(side, 0.35f, 25000000);  // 0.15 for 12 ms was not felt (bout 66)
                break;
            case tg::Event::Missed:
                if (hand.miss == tg::Miss::OtherHand) {
                    Log("gadgets: %s pressed %.0f cm from the %s (%s): it is taken with %s, so "
                        "%s takes nothing, and the grip does not reach the game until it is "
                        "let go",
                        grip, hand.distance, tg::Noun(hand.item), where, side == 0 ? "RG" : "LG",
                        grip);
                    PulseHand(side, 0.3f, 40000000);
                    break;
                }
                Log("gadgets: %s pressed %.0f cm from the %s (%s) and took nothing: %s "
                    "(within %.0f takes)",
                    grip, hand.distance, tg::Noun(hand.item), where, tg::MissName(hand.miss),
                    config.reach);
                break;
            case tg::Event::Took:
                Log("gadgets: %s took the %s (%.0f cm from its place %s); the grip does not "
                    "reach the game while it is held",
                    grip, tg::Noun(hand.item), hand.distance, where);
                PulseHand(side, 0.55f, 35000000);
                if (tg::Throwable(hand.item) && !kiPays) {
                    camera::TopUpGadget(static_cast<int>(hand.item));
                }
                break;
            case tg::Event::Dry:
                Log("gadgets: %s at the %s (%.0f cm): not taken, too little Ki", grip, tg::Noun(hand.item),
                    hand.distance);
                gadgetki::Refuse(gadgetki::OfItem(hand.item), "at its place on the body", handsKi);
                break;
            case tg::Event::AtMouth:
                Log("gadgets: the gourd at the mouth (%.0f cm, in %s; within %.0f): %s there "
                    "is the heal (%s), and %s does not reach the game while it is there",
                    hand.mouth, grip, config.mouthRadius, side == 0 ? "LT" : "RT",
                    tg::HealButtonName(config.heal), side == 0 ? "LT" : "RT");
                PulseHand(side, 0.3f, 25000000);
                break;
            case tg::Event::LeftMouth:
                Log("gadgets: the gourd away from the mouth (%.0f cm; -1 not tracked)%s",
                    hand.mouth,
                    out.keepTrigger[side] ? ": its trigger stays held back from the game until "
                                            "it is let go"
                                          : ": its trigger reaches the game again");
                break;
            case tg::Event::Drank:
                if (hand.pressed && dry) {
                    break;  // too little Ki: refused above
                }
                if (hand.pressed) {
                    Log("gadgets: %s at the mouth: the game's heal (%s for %llu ms)",
                        side == 0 ? "LT" : "RT", tg::HealButtonName(config.heal),
                        static_cast<unsigned long long>(config.healMs));
                    g_gadgetPressItem.store(index, std::memory_order_relaxed);
                    g_gadgetPressTick.store(now, std::memory_order_release);
                    PulseHand(side, 0.9f, 80000000);
                } else {
                    Log("gadgets: %s at the mouth %llu ms after the last heal (at least %llu "
                        "between two): no heal",
                        side == 0 ? "LT" : "RT",
                        static_cast<unsigned long long>(hand.sinceHeal),
                        static_cast<unsigned long long>(config.healGapMs));
                    PulseHand(side, 0.2f, 20000000);
                }
                break;
            case tg::Event::Thrown:
                training::Note(training::Skill::Gadget);
                if (hand.direct) {
                    Log("gadgets: %s let go at %.1f m/s by %s, %.0f deg right of the view and "
                        "%.0f up: made at the hand on the game's next frame (%s, no RB)%s",
                        tg::Noun(hand.item), hand.speed, grip, hand.right, hand.up,
                        tg::AmmoName(tg::QuickFireAmmo(hand.item)),
                        hand.tracked ? "" : "; the hand was NOT tracked at the let-go: its last "
                                            "tracked speed and line");
                    PulseHand(side, 0.6f, 30000000);
                    break;
                }
                Log("gadgets: %s thrown at %.1f m/s by %s, %.0f deg right of the view and %.0f "
                    "up: its tool (%s) is selected, then RB throws it%s",
                    tg::Noun(hand.item), hand.speed, grip, hand.right, hand.up,
                    tg::AmmoName(tg::QuickFireAmmo(hand.item)),
                    config.direct ? " (the direct throw is not ready: the old way)" : "");
                PulseHand(side, 0.6f, 30000000);
                break;
            case tg::Event::Dropped:
                if (putBack[side]) {
                    Log("multi-hold: %s let go of %d kunai held together at %.1f m/s (under %.1f, no throw): "
                        "all put back on the forearm, none spent",
                        grip, heldTogether[side], hand.speed, config.throwSpeed);
                    PulseHand(side, 0.2f, 15000000);
                    break;
                }
                Log("gadgets: %s let go of the %s at %.1f m/s (under %.1f, no throw): it drops to "
                    "the ground below the hand, to pick up again%s",
                    grip, tg::Noun(hand.item), hand.speed, config.throwSpeed,
                    hand.tracked ? "" : " (the hand NOT tracked at the let-go)");
                PulseHand(side, 0.25f, 20000000);
                break;
            case tg::Event::PutBack:
                if (hand.item == tg::Item::Gourd) {
                    Log("gadgets: %s let go of the gourd: put back", grip);
                } else {
                    Log("gadgets: %s let go of the %s at %.1f m/s (%.1f throws): put back", grip,
                        tg::Noun(hand.item), hand.speed, config.throwSpeed);
                }
                PulseHand(side, 0.2f, 15000000);
                break;
            case tg::Event::None:
                break;
        }
    }
    // Each trigger press a gourd keeps from the game, after the heal it made (if any).
    for (int side = 0; side < 2; ++side) {
        const char* trigger = side == 0 ? "LT" : "RT";
        if (out.triggerHeldBack[side] && heldBack[side] == 0) {
            heldBack[side] = now;
            Log("gadgets: %s held back from the game while the gourd is at the mouth", trigger);
        } else if (!out.triggerHeldBack[side] && heldBack[side] != 0) {
            Log("gadgets: %s let go (held back from the game for %llu ms)", trigger,
                static_cast<unsigned long long>(now - heldBack[side]));
            heldBack[side] = 0;
        }
    }
}

// ---------------------------------------------------------------------------------------
// Reins you grab to ride (reins.txt, game/Reins.h). The pose measures the hands on the horse
// (SetReinPose); TakeReins decides which grips hold the reins, before anything else sees the
// grips, and SteerByReins turns the hands into the stick, before the horse's own steering
// (HorseBack, RideAim) takes the stick as it would take the player's.

std::mutex g_reinMutex;
reins::Pose g_reinPose;  // under g_reinMutex, as the tick
uint64_t g_reinPoseTick = 0;
reins::Config g_reinConfig;  // only PollActions' thread
reins::Reins g_reins;
// GetTickCount64 while that grip holds the reins, or 0, for the hands on them (ReinHeld).
std::atomic<uint64_t> g_reinHeldTick[2] = {0, 0};

void ReadReins() {
    static uint64_t read = 0;
    const uint64_t now = GetTickCount64();
    if (read != 0 && now - read < 2000) {
        return;
    }
    read = now;
    const std::wstring path = g_exeDir + L"reins.txt";
    const bool exists = switches::SwitchOnAt(path);
    float numbers[16] = {};
    int count = 0;
    std::string text;
    if (exists) {
        switches::Stream whole(path, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(whole), std::istreambuf_iterator<char>());
    }
    if (exists) {
        // The numbers, in order; a line that starts with a word ("rope ...", the rein's own
        // bones, game/ReinRope.h; "steer ...", "whip ...", the gesture's, game/ReinGesture.h)
        // is not one of them.
        std::istringstream file(text);
        for (std::string line; count < 16 && std::getline(file, line);) {
            const size_t first = line.find_first_not_of(" \t\r");
            if (first == std::string::npos ||
                std::isalpha(static_cast<unsigned char>(line[first]))) {
                continue;
            }
            std::istringstream in(line);
            while (count < 16 && in >> numbers[count]) {
                ++count;
            }
            if (!in.eof()) {
                break;  // a word after the numbers ends them, as before
            }
        }
    }
    reins::Config next = reins::Parse(exists, numbers, count);
    int badWords = 0;
    next.gesture = reingesture::Parse(text, &badWords);
    static bool logged = false;
    if (!logged || !reins::Same(next, g_reinConfig)) {
        logged = true;
        if (next.on && next.gesture.on) {
            const reingesture::Config& g = next.gesture;
            Log("reins: reins.txt ON, steer GESTURE (the default; `steer old` for the old "
                "rules): the reins %.0f cm ahead of Jin's hips, %.0f up; a grip within %.0f cm "
                "takes them. Push them %.0f cm forward: go (a trot, the stick at %.2f). Pull "
                "them back %.0f cm: slower (and down to the trot), %.0f cm: stop; held there "
                "%.1f s or %.0f cm further: back up. To a side: a turn, full at %.0f cm (%.0f cm "
                "steer nothing; the hands' forward difference counts %.2f of it; smoothed over "
                "%.2f s). Whip the reins (a hand down %.0f cm in %.2f s right after it rose): one "
                "step faster, trot -> canter (the stick at %.2f) -> gallop (and L3); no whip for "
                "%.0f s: one step slower%s. The left stick to a side always steers%s",
                next.forward, next.up, next.reach, g.push, g.trot, g.pull, g.stop,
                reingesture::kReverseHold, g.reverse, g.turn, g.dead, g.twist, g.smooth, g.whip,
                reingesture::WhipDetector::kStroke, g.canter, g.decay,
                g.decay > 0.0f ? "" : " (decay 0: the gait holds until a pull)",
                badWords ? " (some steer words in reins.txt were not understood: their "
                           "defaults kept)"
                         : "");
        } else if (next.on) {
            Log("reins: reins.txt ON: the reins %.0f cm ahead of Jin's hips, %.0f up, %.0f to "
                "each side; a grip pressed within %.0f cm takes them. The hands %.0f cm to a "
                "side for a full turn (%.0f cm of drift steers nothing, and the neutral "
                "recentres over %.1f s within it); both back %.0f cm slows, %.0f stops, and "
                "held there %.1f s or %.0f cm further backs up; a flick of the reins (%.0f cm "
                "in 0.15 s) or both forward %.0f cm gallops; held, it goes at %.2f, and the "
                "steer follows over %.2f s; the left stick to a side always steers; within "
                "%.0f cm a press nearer them than the hilt or a gadget takes them too",
                next.forward, next.up, next.halfWidth, next.reach, next.side, next.dead,
                next.recentre, next.brakeStart, next.brakeFull, reins::kReverseHold,
                next.reverse, next.flick, next.push, next.go, next.smooth, next.guard);
        } else {
            Log("reins: off (no reins.txt)");
        }
    }
    g_reinConfig = next;
}

const char* ReinGrip(int side) {
    return side == 0 ? "LG" : "RG";
}

// Getting on and off with the reins (game/ReinMount.h): no_rein_mount.txt turns it off,
// rein_mount.txt may name the buttons and the times. Only PollActions' thread.
reinmount::Config g_mountConfig;
reinmount::Mount g_mount;
reinmount::Output g_mountOut;  // the last update's, for the button (PressReinButton)

void ReadReinMount() {
    static uint64_t read = 0;
    const uint64_t now = GetTickCount64();
    if (read != 0 && now - read < 2000) {
        return;
    }
    read = now;
    const bool off = switches::SwitchOn(g_exeDir, L"no_rein_mount.txt");
    char text[256] = {};
    {
        switches::Stream file(g_exeDir, L"rein_mount.txt");
        if (file) {
            file.read(text, sizeof(text) - 1);  // what was read stays, ended by a 0
        }
    }
    const reinmount::Config next = reinmount::Parse(!off, text);
    static bool logged = false;
    if (!logged || !reinmount::Same(next, g_mountConfig)) {
        logged = true;
        if (next.on) {
            Log("reins: getting on with them ON: on foot a grip within %.0f cm of his horse's "
                "reins (lit at the saddle) presses %s to get on, up to %d times while held",
                next.reach, reinmount::ButtonName(next.mount), reinmount::kTries);
            if (next.letGoDismount) {
                Log("reins: getting off with them ON (letgo): riding, no hand on them for %.1f s "
                    "(%.1f after the sword, the bow or a gadget) presses %s",
                    next.letGo, std::fmax(next.letGo, next.afterWeapon),
                    reinmount::ButtonName(next.dismount));
            } else {
                Log("reins: letting go of them in the saddle drops them; the horse stands");
            }
        } else {
            Log("reins: getting on and off with them off (no_rein_mount.txt)");
        }
    }
    g_mountConfig = next;
}

// The cm from each hand to the nearest gadget it would take now (within its reach), or -1.
void NearestGadgets(float out[2]) {
    namespace tg = torsogadgets;
    out[0] = out[1] = -1.0f;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_gadgetMutex);
    if (!g_gadgetConfig.on || g_gadgetReachTick == 0 || now - g_gadgetReachTick > 200 ||
        !g_gadgetReach.known) {
        return;
    }
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < tg::kItems; ++i) {
            const tg::Item item = tg::kPlaces[i].item;
            const float d = g_gadgetReach.distance[side][i];
            if (tg::kPlaces[i].built && tg::HandTakes(item, side) && d >= 0.0f &&
                d <= tg::ItemReach(g_gadgetConfig, item) && (out[side] < 0.0f || d < out[side])) {
                out[side] = d;
            }
        }
    }
}

// The mount's or dismount's button (ReinMount.h), after the sword's buttons, which drop Y
// while the sword is put away.
void PressReinButton(input::GamepadState* pad) {
    if (!g_mountOut.press) {
        return;
    }
    switch (g_mountOut.button) {
        case reinmount::Button::Y: pad->y = true; break;
        case reinmount::Button::B: pad->b = true; break;
        case reinmount::Button::A: pad->a = true; break;
        case reinmount::Button::RT: pad->rightTrigger = 1.0f; break;
        case reinmount::Button::X: pad->x = true; break;
    }
}

// The interaction system (game/Interaction.h, docs/INTERACTION.md; auto_interact.txt, and the
// older auto_mount.txt and auto_traverse.txt): getting on his horse, squeeze-throughs,
// crawlspaces, doors, loot, talking and any other prompt of the game's, done when Jin walks into
// them (each kind's `auto`) or when the player squeezes the right trigger with one in range (its
// `trigger`). The detectors fill each kind's Sample here: the horse from CameraProbe's
// MeasureAutoMount (SetAutoMountSeen), the prompts from the game's CURRENT interact
// (HandInteractGame.cpp's scene, sorted by Interaction.h PromptKind). The registry decides;
// PlayAutoInteract does it: the kind's game call (the horse's mount asked by key, DirectAsk.h;
// the prompts' SetState) or its pad button. After everything else.
std::mutex g_autoSeenMutex;
automount::Seen g_autoSeen;  // under g_autoSeenMutex, as the tick
uint64_t g_autoSeenTick = 0;

bool InteractFight(uint64_t now);
bool g_vrPromptUp = false;  // VrPromptLine: LOW HEALTH or DOWNED is on the banners' strip (the XR thread)

namespace ai = interaction;

// The direct game calls, by kind: what a kind whose `via` is Call does on its call's tries. The
// prompts' is the game's SetState(interact, 2), on the game's thread at the next camera update
// (HandInteractGame.cpp); the horse's is the game's own mount ask (DirectAsk.h Action::Mount),
// run as a Flow in PlayAutoInteract (RT when the game says no), so it has none here.
using AutoCall = bool (*)(uintptr_t target);
bool AutoCallSetState(uintptr_t target) {
    return handinteract::RequestSetState(target);
}
constexpr AutoCall kAutoCalls[ai::kKindCount] = {nullptr,          AutoCallSetState,
                                                 AutoCallSetState, AutoCallSetState,
                                                 AutoCallSetState, AutoCallSetState,
                                                 AutoCallSetState, AutoCallSetState};

void PressAutoButton(input::GamepadState* pad, ai::Button b) {
    switch (b) {
        case ai::Button::Y: pad->y = true; break;
        case ai::Button::RT: pad->rightTrigger = 1.0f; break;
        case ai::Button::A: pad->a = true; break;
        case ai::Button::B: pad->b = true; break;
        case ai::Button::X: pad->x = true; break;
    }
}

// The file text, or empty with `*exists` false.
std::string ReadSwitchText(const wchar_t* name, bool* exists) {
    const std::wstring path = g_exeDir + name;
    *exists = switches::SwitchOnAt(path);
    std::string text;
    if (*exists) {
        switches::Stream file(path);
        std::getline(file, text, '\0');
    }
    return text;
}

// The three files, every 2 s; each kind's rules logged when they change.
void ReadAutoInteract(ai::Config* config, autotraverse::Config* words) {
    static uint64_t read = 0;
    static bool logged = false;
    static autotraverse::Config traverseWas;
    const uint64_t now = GetTickCount64();
    if (read != 0 && now - read < 2000) return;
    read = now;
    bool mountFile = false, traverseFile = false, interactFile = false;
    const std::string mount = ReadSwitchText(L"auto_mount.txt", &mountFile);
    const std::string traverseText = ReadSwitchText(L"auto_traverse.txt", &traverseFile);
    const std::string interact = ReadSwitchText(L"auto_interact.txt", &interactFile);
    ai::Config next;
    if (mountFile) ai::ApplyMountFile(mount, &next);
    autotraverse::Config traverse = autotraverse::Parse(traverseFile, traverseText);
    ai::ApplyTraverse(traverse, &next);
    if (interactFile) next = ai::Parse(interact, next);
    // walkup.txt `noactivities`: the table's activities on the trigger only; `nocollect`: the
    // Collect prompts and loot on the trigger only.
    const walkup::Config walkupWords = walkup::Current();
    if (!walkupWords.activities) next[ai::Kind::Activity].autoOn = false;
    if (!walkupWords.collect) next[ai::Kind::Loot].autoOn = false;
    // The prompts' detector (HandInteractGame.cpp) runs while any prompt kind is on.
    traverse.on = traverse.probe = false;
    for (const ai::KindInfo& info : ai::kKinds) {
        if (!info.prompt) continue;
        traverse.on = traverse.on || next[info.kind].on;
        traverse.probe = traverse.probe || (next[info.kind].on && next[info.kind].probe);
    }
    handinteract::SetTraverse(traverse);
    if (!logged || next != *config || traverse != traverseWas) {
        for (int i = 0; i < ai::kKindCount; ++i) {
            if (logged && next.rules[i] == config->rules[i]) continue;
            char words[520];
            ai::Describe(ai::kKinds[i].kind, next.rules[i], words, sizeof(words));
            Log("%s: %s", ai::kName, words);
        }
        if (!logged || traverse != traverseWas) {
            Log("%s: files: auto_interact.txt %s, auto_mount.txt %s, auto_traverse.txt %s; the "
                "prompts' detector %s (navigation flag %s, %d text id(s), %d icon(s), prompt %s); "
                "%d talk icon(s), %d talk text(s); the tune %s%s",
                ai::kName, interactFile ? "read" : "none", mountFile ? "read" : "none",
                traverseFile ? "read" : "none", traverse.on ? "on" : "off",
                traverse.byNavigation ? "used" : "NOT used", traverse.texts, traverse.icons,
                traverse.hide ? "hidden" : "shown", next.talkIcons, next.talkTexts,
                ai::kOvertuned ? "OVERTUNED (Interaction.h tune block)" : "measured",
                traverse.on && !handinteract::Hooked()
                    ? "; the game's interacts are NOT followed (no hook): no prompt is taken"
                    : "");
        }
        logged = true;
        traverseWas = traverse;
    }
    *config = next;
    *words = traverse;
}

// The arm-swing sprint (arm_sprint.txt, game/ArmSprint.h, docs/ARM-SWING-SPRINT.md): running arms
// (both hands pumping in opposite phase) move Jin, faster the harder they pump: the stick's walk
// and run, the game's sprint (its L3 click, through the same pad as the player's: ViGEm or the
// direct pad), and past it his ground speed set by the arms' speed, up to `max` x the sprint
// (RoomMove.cpp's move hook scales the step to it). The player's own stick keeps its way and is only ever raised. `probe`: the detector
// runs and logs, nothing reaches the pad or Jin. Read every 2 s; after the auto interactions.
void ReadArmSprint(armsprint::Config* config) {
    static uint64_t read = 0;
    static bool logged = false;
    const uint64_t now = GetTickCount64();
    if (read != 0 && now - read < 2000) return;
    read = now;
    bool exists = false;
    const std::string text = ReadSwitchText(L"arm_sprint.txt", &exists);
    const armsprint::Config next = armsprint::Parse(exists, text);
    if (!logged || next != *config) {
        char words[200];
        armsprint::Describe(next, words, sizeof(words));
        Log("armsprint: %s (arm_sprint.txt %s)", words, exists ? "read" : "none: the default");
        logged = true;
    }
    *config = next;
}

void PlayArmSprint(input::GamepadState* pad, const SwordState& sword, bool blocked) {
    static armsprint::Config config;
    static armsprint::Detector detector;
    static armsprint::Clicker clicker;
    static armsprint::Boost boost;  // the multiple sent, and the dash after a burst
    static uint64_t burstSaid = 0;
    static bool wasSprint = false;
    static bool wasActive = false;
    static LARGE_INTEGER last{};
    static uint64_t lastLog = 0;
    static uint32_t gates[armsprint::kGateCount] = {};
    static uint32_t frames = 0, pushed = 0, clicked = 0;
    static float mostEffort = 0.0f, mostStretch = 1.0f;
    ReadArmSprint(&config);
    mushinloco::WantGait(config.Runs());  // the game's run and sprint speeds, read twice a second
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart == 0
                         ? 0.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    last = time;
    const uint64_t now = GetTickCount64();
    armsprint::Frame f;
    f.dt = dt;
    for (int side = 0; side < 2; ++side) {
        f.tracked[side] = g_handPoseValid[side].load(std::memory_order_relaxed) &&
                          now - g_handPoseTick[side].load(std::memory_order_relaxed) <= 100;
        for (int i = 0; i < 3; ++i) {
            f.hand[side][i] = g_handRaw[side][i].load(std::memory_order_relaxed);
        }
    }
    f.headTracked = g_headPoseValid.load(std::memory_order_relaxed);
    for (int i = 0; i < 3; ++i) f.head[i] = g_headPosition[i].load(std::memory_order_relaxed);
    {
        const float x = g_headOrientation[0].load(std::memory_order_relaxed);
        const float y = g_headOrientation[1].load(std::memory_order_relaxed);
        const float z = g_headOrientation[2].load(std::memory_order_relaxed);
        const float w = g_headOrientation[3].load(std::memory_order_relaxed);
        // The view's -Z on the floor (X, Z).
        f.forward[0] = -2.0f * (x * z + w * y);
        f.forward[1] = -(1.0f - 2.0f * (x * x + y * y));
    }
    const uint64_t rideTick = g_rideTick.load(std::memory_order_acquire);
    f.riding = rideTick != 0 && now - rideTick <= 200;
    f.onFoot = roommove::OnFoot();
    f.mushin = mushin::Active();
    f.blocked = blocked;
    f.fists = g_fistStance.load(std::memory_order_relaxed);
    f.bow = BowGripHeld();
    f.bladeInHand = BladeInHand(sword);
    f.fight = roommove::InFight();
    const armsprint::Reading r = detector.Update(f, config);
    const float effort = r.active ? r.effort : detector.tail();
    const armsprint::Speed speed = armsprint::Map(effort, r.active, wasSprint, config.max,
                                                    config.curve);
    wasSprint = speed.sprint;
    // The multiple: what the arms' speed asks now (not the eased effort: a burst must rise fast),
    // followed by the boost, which also carries a dash on after the arms stop (ArmSprint.h Boost).
    const bool hard = armsprint::HardGate(r.gate) || !config.Acts();
    const float asked = r.active ? armsprint::SprintMultiple(
                                       armsprint::Detector::EffortOf(r.energy), config.max,
                                       config.curve)
                                 : 1.0f;
    const float boosted = boost.Update(r.active, asked, hard, dt);
    // Past the sprint's threshold, and through the dash, the arms push the stick all the way.
    const float armsPush =
        boost.keepsStick() || (r.active && boosted > 1.0f) ? 1.0f : speed.stick;
    float run = 0.0f, sprint = 0.0f;
    mushinloco::GaitSpeeds(&run, &sprint);
    const float jinSpeed = roommove::JinSpeed();
    const bool acts = config.Acts();
    bool moved = false, click = false;
    if (acts) {
        float x = pad->leftStickX, y = pad->leftStickY;
        const float playerPush = std::sqrt(x * x + y * y);
        moved = armsprint::Merge(&x, &y, armsPush, config.direction, r.swingWay);
        if (moved) {
            pad->leftStickX = x;
            pad->leftStickY = y;
            roommove::SetStick(std::sqrt(x * x + y * y));  // the combat pace sees the arms' push
        }
        // The arms drive him whether they pushed the stick or the player's own push was already
        // more (2026-12-10: a full stick plus arms counted as "not moved", so the multiple and the
        // L3 click flickered off and on: "69 of 72 frames pushed the stick ... clicks 29").
        const bool driving = moved || (armsPush > 0.0f && std::isfinite(playerPush) &&
                                       playerPush >= armsprint::kStickDead);
        click = clicker.Update(speed.sprint && driving, dt, jinSpeed, run, sprint);
        if (click) pad->leftThumb = true;  // the game's sprint (after the player's L3 was read)
        // From the sprint's threshold up, his ground speed is the arms' (x the base: RoomMove.cpp
        // ArmSprintStep, ArmSprint.h StepBase), whether the game sprints or not.
        const bool boosting = driving && boosted > 1.0f;
        roommove::SetArmSprint(boosting ? boosted : 1.0f,
                               boosting ? std::fmax(r.energy, 0.01f) : 0.0f);
        if (boost.burst() && (burstSaid == 0 || now - burstSaid >= 1000)) {
            burstSaid = now;
            Log("armsprint: dash burst: x%.2f as the arms stopped (most x%.2f, after %.1f s of "
                "arms); it runs down to x1 over %.1f s, the stick kept pushed above x%.2f",
                boost.from(), boost.peak(), boost.ranFor(), armsprint::kDashDecay,
                armsprint::kDashKeep);
        }
    } else {
        clicker.Update(false, dt, jinSpeed, run, sprint);
        boost.Reset();
        roommove::SetArmSprint(1.0f);
    }
    // The arms drive his steps now: no fist punches or lunges (PunchAssist.h; bout 292, 11:23:00:
    // every running arm swing was a "right punch" lunge along the gaze).
    g_armSprintTick.store(acts && (r.active || boost.keepsStick()) ? now : 0,
                          std::memory_order_relaxed);
    // A light buzz in both hands as the sprint starts.
    static bool buzzed = false;
    const bool sprinting = acts && speed.sprint && (moved || boosted > 1.0f);
    if (sprinting && !buzzed) {
        PulseHand(0, 0.25f, 30000000);
        PulseHand(1, 0.25f, 30000000);
    }
    buzzed = sprinting;
    // The log: each start and end, and once a second while the arms move or the probe runs.
    if (config.Runs()) {
        ++frames;
        ++gates[static_cast<int>(r.gate)];
        pushed += moved ? 1 : 0;
        clicked += click ? 1 : 0;
        mostEffort = std::fmax(mostEffort, r.effort);
        mostStretch = std::fmax(mostStretch, boosted);
    }
    if (config.Runs() && r.active != wasActive) {
        Log("armsprint: %s%s (energy %.2f m/s, opposite phase %.2f, balance %.2f, cadence %.2f "
            "Hz, effort %.2f; stick (%.2f,%.2f), run %.0f / sprint %.0f cm/s, Jin %.0f cm/s)",
            r.active ? "the arms run: START" : "END: ", r.active ? "" : armsprint::GateName(r.gate),
            r.energy, r.anti, r.balance, r.cadence, r.effort, pad->leftStickX, pad->leftStickY,
            run, sprint, jinSpeed);
    }
    wasActive = r.active;
    const bool busy = r.active || r.energy > armsprint::kStopEnergy || effort > 0.0f ||
                      boost.dashing();
    if (config.Runs() && (busy || config.probe) && now - lastLog >= 1000) {
        lastLog = now;
        char spread[400];
        int at = 0;
        for (int i = 0; i < armsprint::kGateCount && at < static_cast<int>(sizeof(spread)) - 40;
             ++i) {
            if (gates[i] == 0) continue;
            at += std::snprintf(spread + at, sizeof(spread) - static_cast<size_t>(at), "%s%s %u",
                                at ? ", " : "", armsprint::GateName(static_cast<armsprint::Gate>(i)),
                                gates[i]);
        }
        if (at == 0) spread[0] = '\0';
        Log("armsprint%s: %s; energy %.2f m/s (x%.2f), opposite phase %.2f, balance %.2f, cadence "
            "%.2f Hz, way %.0f deg; effort %.2f (most %.2f) -> stick %.2f%s, sprint %s, x%.2f%s "
            "(most x%.2f); %u of %u frames pushed the stick, %u with L3 (clicks %d); run %.0f / "
            "sprint %.0f cm/s%s, Jin %.0f cm/s; frames: %s",
            config.probe ? " PROBE (nothing sent)" : "", armsprint::GateName(r.gate), r.energy,
            config.sensitivity, r.anti, r.balance, r.cadence, r.swingWay * 57.2957795f, r.effort,
            mostEffort, armsPush, moved ? " (sent)" : "", speed.sprint ? "asked" : "no",
            boosted, boost.dashing() ? " (dash)" : "", mostStretch, pushed, frames, clicked,
            clicker.clicks(), run, sprint,
            run > 0.0f ? "" : " (run not read: the step's base falls back)", jinSpeed, spread);
        for (uint32_t& g : gates) g = 0;
        frames = pushed = clicked = 0;
        mostEffort = 0.0f;
        mostStretch = 1.0f;
    }
}

// `rightTrigger`: the player's own right trigger, before the fist gate and the mod's buttons;
// `rightGrip`: his right grip squeezed (with the trigger, the fist's: never an interaction).
void PlayAutoInteract(input::GamepadState* pad, const SwordState& sword, bool blocked,
                      float rightTrigger, bool rightGrip) {
    namespace da = directask;
    static ai::Config config;
    static ai::Registry registry;
    static autotraverse::Config words;  // the prompts' detector words (auto_traverse.txt)
    static int riding = -1;
    static da::Flow mountFlow;          // the horse's call: the game's mount asked by key
    static uint32_t mountNumber = 0;
    static uint64_t padUntil[ai::kKindCount] = {};  // a call that could not be made: its button
    ReadAutoInteract(&config, &words);
    const uint64_t now = GetTickCount64();
    ai::Frame f;
    // The horse (AutoMount.h's geometry).
    automount::Seen seen;
    {
        std::lock_guard lock(g_autoSeenMutex);
        if (g_autoSeenTick != 0 && now - g_autoSeenTick <= 300) seen = g_autoSeen;
    }
    const bool dismounted = seen.riding == 0 && riding == 1;
    if (seen.riding != -1) riding = seen.riding;
    const ai::Rules& horseRules = config[ai::Kind::Horse];
    {
        ai::Sample& h = f.sample[static_cast<int>(ai::Kind::Horse)];
        h.present = seen.riding == 0 && seen.horse;
        h.target = 1;  // his horse: one at a time; leaving the zone re-arms it
        h.reach = h.present ? automount::Reach(seen.place, horseRules.radius) : INFINITY;
        h.moved = seen.moved;
        h.approach = seen.approach;
        h.rise = seen.rise;
        h.facingCos = seen.facingCos;
        h.done = seen.riding == 1;
        h.opposite = dismounted;
    }
    const bool play = !blocked && !CutsceneDetected() && !clockslot::CutsceneNow(now);
    const bool gadget = g_gadgetGrip[0].load(std::memory_order_relaxed) ||
                        g_gadgetGrip[1].load(std::memory_order_relaxed);
    const uint64_t bowTick = g_bowGripTick.load(std::memory_order_relaxed);
    const bool bowUp = LeftTriggerHeld() || (bowTick != 0 && now - bowTick <= 200);
    const bool swordOut = sword.known && (!sword.stored || sword.moving || sword.tanto);
    // The fist stance (FistGate.h): both hands free fists = hand-to-hand, no interaction.
    const bool fist = FistGateNow().stance;
    {
        ai::Blockers& b = f.blockers[static_cast<int>(ai::Kind::Horse)];
        b.notPlay = !play;
        b.busy = swordOut || bowUp || gadget;
        b.fist = fist;
        b.tooFast = seen.horseSpeed > automount::kHorseFast;
    }
    // The prompts: the game's CURRENT interact, by what it is (Interaction.h PromptKind).
    handinteract::Scene scene;
    const bool sceneKnown = handinteract::LatestScene(&scene, 300);
    const int current = sceneKnown ? handinteract::Current(scene) : -1;
    const handinteract::Target* target = current >= 0 ? &scene.t[current] : nullptr;
    const walkup::Config walkupTable = walkup::Current();  // its text-id table (Walkup.h)
    // A bamboo stand's prompt is PlayBamboo's (cut in normal play): never the game's minigame.
    const ai::Kind promptKind = target && !walkup::OwnStandPrompt(walkupTable, target->facts.text)
                                    ? ai::PromptKind(words, target->facts, config, &walkupTable)
                                    : ai::Kind::Count;
    const float stick = std::fmin(1.0f, std::hypot(pad->leftStickX, pad->leftStickY));
    bool ridingNow = false;
    {
        std::lock_guard lock(g_reinMutex);
        const bool fresh = g_reinPoseTick != 0 && now - g_reinPoseTick <= 300;
        ridingNow = fresh && g_reinPose.known && g_reinPose.riding;
    }
    if (target && promptKind != ai::Kind::Count) {
        const ai::Rules& r = config[promptKind];
        ai::Sample& p = f.sample[static_cast<int>(promptKind)];
        const bool placed = target->jin >= 0.0f &&
                            (target->toward[0] != 0.0f || target->toward[1] != 0.0f);
        p.present = true;
        p.target = target->id;
        // The game's CURRENT is its own zone; the radius only when its place is known.
        p.reach = placed && r.radius > 0.0f ? target->jin / r.radius : 0.0f;
        p.moved = scene.jinKnown;
        p.approach = scene.jinKnown ? scene.velocity[0] * scene.facing[0] +
                                          scene.velocity[1] * scene.facing[1]
                                    : 0.0f;
        p.speed = scene.jinKnown ? std::hypot(scene.velocity[0], scene.velocity[1]) : NAN;
        p.stick = stick;
        p.facingCos = placed && scene.jinKnown ? scene.facing[0] * target->toward[0] +
                                                     scene.facing[1] * target->toward[1]
                                               : NAN;
        p.hold = target->facts.hold;
        ai::Blockers& b = f.blockers[static_cast<int>(promptKind)];
        b.notPlay = blocked;
        b.busy = swordOut || bowUp || gadget;
        b.riding = ridingNow;
        b.fist = fist;
        b.fight = r.on && r.autoOn && InteractFight(now);
    }
    // Someone of a freed village to talk to (dialogue.txt, game/DialogueGame.h; Walkup.h TalkGate): the right
    // trigger begins the talk. Loot, a door, a way through, an activity and the horse in reach go first; the
    // game's own talk, and a prompt no row names (its merchants', for all we know), do not: a hand's touch
    // still does those.
    if (dialogue::Wanted()) {
        const ai::Sample& h = f.sample[static_cast<int>(ai::Kind::Horse)];
        dialogue::XrIn talk;
        talk.trigger = rightTrigger;
        talk.blocked = blocked;
        talk.theirs = (h.present && h.reach <= 1.0f) ||
                      (target && promptKind != ai::Kind::Prompt && promptKind != ai::Kind::Talk);
        talk.blade = swordOut;
        talk.busy = bowUp || gadget || fist || rightGrip || ridingNow;
        talk.fight = InteractFight(now);
        talk.stripTaken = g_vrPromptUp;
        talk.gameText = target ? target->facts.text : 0;
        const dialogue::XrOut said = dialogue::XrTick(talk);
        if (said.took) {
            chihomura::TriggerSpent("a talk's");  // its hold is not Chi-Homura's
            rightTrigger = 0.0f;
            pad->rightTrigger = 0.0f;
        }
        if (said.tick) PulseHand(1, 0.15f, 15000000);
    }
    ai::Decision d[ai::kKindCount];
    ai::TriggerIn trigger;
    trigger.value = rightTrigger;
    trigger.fist = rightGrip;
    const ai::Result res = registry.Update(config, f, now, d, trigger);
    // The right trigger is the interaction's: off the game's pad (a kind's own RT is put back
    // below when that is its button).
    if (res.took) pad->rightTrigger = 0.0f;
    // What the trigger would do now, when it changes: a light tick in the right hand on coming
    // into range, so the player knows the trigger has something.
    static int inRangeWas = -1;
    if (res.inRange != inRangeWas) {
        if (res.inRange >= 0) {
            const ai::Kind k = ai::kKinds[res.inRange].kind;
            const ai::Rules& r = config.rules[res.inRange];
            const ai::Sample& s = f.sample[res.inRange];
            if (k == ai::Kind::Horse) {
                Log("%s: horse IN range %.0f cm from the saddle (zone %.0f): the right trigger "
                    "gets on", ai::kName, std::hypot(seen.place.forward, seen.place.left),
                    r.radius);
            } else {
                Log("%s: %s target %llX in range (%s): the right trigger -> %s", ai::kName,
                    ai::kKinds[res.inRange].name, static_cast<unsigned long long>(s.target),
                    s.reach > 0.0f ? "placed" : "the game's own prompt",
                    r.via == ai::Via::Call ? "the game's call" : ai::ButtonName(r.button));
            }
            static uint64_t ticked = 0;  // a flickering prompt ticks once
            if (!r.probe && now - ticked >= 1500) {
                ticked = now;
                PulseHand(1, 0.15f, 15000000);
            }
        } else {
            Log("%s: nothing in range: the right trigger is the game's", ai::kName);
        }
        inRangeWas = res.inRange;
    }
    static uint64_t nothingSaid = 0;
    if (res.pressed && res.inRange < 0 && now - nothingSaid >= 2000) {
        nothingSaid = now;
        Log("%s: right trigger pressed with nothing in range: it goes to the game (horse %s, "
            "prompt %s)", ai::kName,
            !seen.horse ? "not found" : seen.riding != 0 ? "ridden or not known" : "out of range",
            target ? ai::kKinds[static_cast<int>(promptKind)].name : "none");
    }
    // Doing it, and the log (each kind's decisions: events at once, refusals and the state once a
    // second while its target is there).
    static uint64_t lastSaid[ai::kKindCount] = {};
    static uint64_t lastRefused[ai::kKindCount] = {};
    for (int i = 0; i < ai::kKindCount; ++i) {
        const ai::Kind kind = ai::kKinds[i].kind;
        const ai::Rules& r = config.rules[i];
        const ai::Sample& s = f.sample[i];
        const ai::Decision& o = d[i];
        const char* name = ai::kKinds[i].name;
        const bool horse = kind == ai::Kind::Horse;
        char where[220] = "";
        if (horse) {
            std::snprintf(where, sizeof(where),
                          "his feet %.0f fwd %.0f left %.0f up cm from the saddle (%s), %.2f of "
                          "the full zone (%.0f cm), toward it %.0f cm/s, up %.0f, facing cos "
                          "%.2f, the horse %.0f cm/s",
                          seen.place.forward, seen.place.left, seen.place.up,
                          seen.fromWorld ? "his own horse, from the world" : "the last ridden",
                          s.reach, r.radius, s.approach, s.rise, s.facingCos, seen.horseSpeed);
        } else {
            std::snprintf(where, sizeof(where),
                          "interact %llX, %s, walking %.0f cm/s along his facing, stick %.2f, "
                          "hold %.2f s",
                          static_cast<unsigned long long>(s.target),
                          s.reach > 0.0f ? "placed" : "the game's own zone", s.approach, s.stick,
                          s.hold);
        }
        const char* how = o.byTrigger ? "right trigger" : "walked in";
        switch (o.event) {
            case ai::Event::Act:
            case ai::Event::Retry: {
                const char* what = o.event == ai::Event::Act ? "ACT" : "again";
                if (o.call && horse) {
                    const bool direct = da::On(da::Action::Mount);
                    if (direct && mountFlow.Start(true, now, r.holdMs)) {
                        mountNumber = da::Box().Post(da::Action::Mount);
                    } else {
                        padUntil[i] = now + r.holdMs;
                    }
                    Log("%s: horse %s (%s): %s (try %d of %d, gate %s): %s", ai::kName, what, how,
                        direct ? "the game's mount asked by key, RT if it says no"
                               : "RT (vr_input.txt mount_direct off)",
                        o.tries, r.tries, ai::GateName(o.gate.state), where);
                } else if (o.call) {
                    const AutoCall call = kAutoCalls[i];
                    const bool asked = call && call(o.target);
                    if (!asked) padUntil[i] = now + ai::HoldMs(r, s);
                    Log("%s: %s %s (%s): the game's call %s (try %d): %s", ai::kName, name, what,
                        how, asked ? "asked" : "NOT available: its button instead", o.tries,
                        where);
                } else {
                    Log("%s: %s %s (%s): %s held %u ms (try %d of %d, gate %s): %s", ai::kName,
                        name, what, how, ai::ButtonName(r.button), o.holdMs, o.tries, r.tries,
                        ai::GateName(o.gate.state), where);
                }
                if (!horse) handinteract::NoteTaken(o.target);
                // walkup.txt's Collect prompts and loot taken by walking up: one line each.
                if (kind == ai::Kind::Loot && !o.byTrigger) {
                    static uint32_t collects = 0;
                    const bool same = target && target->id == o.target;
                    const int row = same ? walkup::RowOf(walkupTable, target->facts.text) : -1;
                    ++collects;
                    Log("%s: AUTO-COLLECT #%u (%s, try %d): %s, text %016llX, interact %llX, %.0f "
                        "cm from Jin, %.0f cm/s (%.0f along his facing): %s",
                        walkup::kName, collects, o.event == ai::Event::Act ? "walked up" : "again",
                        o.tries, row >= 0 ? walkup::kRows[row].name : "loot (no row: a container)",
                        static_cast<unsigned long long>(same ? target->facts.text : 0),
                        static_cast<unsigned long long>(o.target), same ? target->jin : -1.0f,
                        std::isfinite(s.speed) ? s.speed : -1.0f, s.approach,
                        o.call ? "the game's call" : ai::ButtonName(r.button));
                }
                if (o.event == ai::Event::Act) {
                    PulseHand(0, 0.3f, 25000000);
                    PulseHand(1, 0.3f, 25000000);
                }
                break;
            }
            case ai::Event::Would:
                Log("%s: %s: PROBE: would act now (%s): %s", ai::kName, name, how, where);
                break;
            case ai::Event::Release:
                Log("%s: %s: %s up", ai::kName, name, ai::ButtonName(r.button));
                break;
            case ai::Event::Opposite:
                Log("%s: %s: %s: gate SHUT for %.1f s, then %.0f%% of the zone and %.0f cm/s, "
                    "the full zone after %.1f s more (the right trigger works through it)",
                    ai::kName, name, ai::kKinds[i].opposite ? ai::kKinds[i].opposite : "opposite",
                    r.shut, r.hardScale * 100.0f, r.hardSpeed, r.ease);
                break;
            case ai::Event::GateMove:
                Log("%s: %s: gate %s (%.1f s after): zone %.0f%%, %.0f cm/s", ai::kName, name,
                    ai::GateName(o.gate.state), o.off, o.gate.scale * 100.0f, o.gate.speed);
                break;
            case ai::Event::Refused:
                if (o.byTrigger) {
                    Log("%s: %s: right trigger at it, but %s: the trigger is the game's: %s",
                        ai::kName, name, ai::WhyText(o.why), where);
                } else if (now - lastRefused[i] >= 1000) {
                    lastRefused[i] = now;
                    Log("%s: %s: would act, but %s: %s", ai::kName, name, ai::WhyText(o.why),
                        where);
                }
                break;
            case ai::Event::Spent:
                Log("%s: %s: %d tries and still there: leave it to try again, or the right trigger",
                    ai::kName, name, r.tries);
                break;
            case ai::Event::None: break;
        }
        if (o.hold || now < padUntil[i]) PressAutoButton(pad, r.button);
        // The state, once a second while the target is there (the horse: within two zones).
        const bool close = s.present && (!horse || s.reach <= 2.0f);
        if (r.on && close && o.event == ai::Event::None && now - lastSaid[i] >= 1000) {
            lastSaid[i] = now;
            Log("%s: %s: %s (gate %s, zone %.0f%%, needs %.0f cm/s%s%s): %s", ai::kName, name,
                ai::WhyText(o.why), ai::GateName(o.gate.state), o.gate.scale * 100.0f,
                o.gate.speed, o.inZone ? "; IN the zone" : "",
                o.approaching ? ", approaching" : "", where);
        }
    }
    // The horse's call: the game's answer, then RT if it said no or did not answer in time.
    if (mountFlow.busy() && DirectPress(da::Action::Mount, &mountFlow, &mountNumber, now)) {
        PressAutoButton(pad, horseRules.button);
    }
}

// A fight for the interacts: the game's own flag, or an enemy within 15 m (looked at 4 times a
// second). The hand interacts and the traversals (auto_traverse.txt) both ask.
bool InteractFight(uint64_t now) {
    static uint64_t lookedAt = 0;
    static bool foeNear = false;
    if (now - lookedAt >= 250) {
        lookedAt = now;
        debugtools::NearFoe foes[16];
        int everyone = 0;
        const int n = debugtools::NearFoes(foes, 16, &everyone);
        foeNear = false;
        for (int i = 0; i < n; ++i) {
            foeNear = foeNear || std::hypot(foes[i].dx, foes[i].dy) <= 1500.0f;
        }
    }
    return roommove::GameFight() || foeNear;
}

// The bamboo strike by real cuts. By default in normal play (PlayOwnStand, below). With `bamboo
// game` (dev; walkup.txt, game/Walkup.h, docs/WALKUP-INTERACTIONS.md sections 5 and 10): while the
// game's script reads the strikes (btnks 94..99: the minigame runs), a cut of
// the drawn katana in the right hand faster than `bamboo_speed` is a clean cut (one line per cut:
// speed, contact height, tilt, accepted or why not). `bamboo_cuts` clean cuts answer the game's own
// read of BambooStrikeExit (WalkupGame.cpp's native hooks: no pad), and once the script stops
// reading, the stand's own task is asked Complete on the game's thread (walkup::AskComplete: the
// task's on-Complete effects are the reward and the cut stalks). No strike is answered unless
// `bamboo strikes` (dev: the old way, the strike the script reads alone, else the cut's way).
// Sheathing leaves it only when the katana was seen drawn during it (walkup::SheatheGate). Without
// the hooks, or with `pad`, the pad's button for kBambooPadMs. While it runs, A, X, Y, B, LB and
// RT from the mod's other systems are kept off the pad: each is one of its strikes. Each answer is
// one intent line (xr/Intents.h BambooStrike, BambooExit).
constexpr uint64_t kBambooPadMs = 100;

void PressStrikeButton(input::GamepadState* pad, walkup::Strike s) {
    switch (s) {
        case walkup::Strike::A: pad->a = true; break;
        case walkup::Strike::X: pad->x = true; break;
        case walkup::Strike::Y: pad->y = true; break;
        case walkup::Strike::B: pad->b = true; break;
        case walkup::Strike::LB: pad->leftShoulder = true; break;
        case walkup::Strike::Exit: pad->rightTrigger = 1.0f; break;
        case walkup::Strike::None: break;
    }
}

// The stand cut in normal play (Walkup.h section 12; bout 368): the game's minigame is an outside
// camera with Jin's scripted pose, so it is never started. While the stand's prompt is near, the
// right trigger and Y are kept off the game's pad (they are its `Use`) and the trigger begins the
// stand's count; WalkupGame.cpp judges the blade's own swings there and completes the stand. Here:
// the player's side of it, and what the hands feel and hear. A minigame that runs all the same is
// left at once (its exit answered, GameLeaver), so nobody is stuck outside the body.
void PlayOwnStand(input::GamepadState* pad, const SwordState& sword, float rightTrigger,
                  const walkup::Config& c, bool session, uint64_t now) {
    namespace wu = walkup;
    namespace hi = handinteract;
    static wu::GameLeaver leaver;
    static uint64_t leavePad = 0, nearAt = 0;
    static bool triggerWas = false, buttonWas = false, inHandWas = false;
    const int before = leaver.Tries();
    const int leave = leaver.Update(now, session);
    if (leave > 0) {
        const bool direct = wu::Press(wu::kStrikeExit);
        if (!direct || leave >= 3) leavePad = now + kBambooPadMs;
        if (leave <= 5 || leave % 10 == 0) {
            Log("%s: bamboo: the game's own minigame runs (its outside camera): LEFT at once, try %d (%s%s): "
                "the stand is cut in normal play", wu::kName, leave,
                direct ? "its exit's read answered" : "no native hooks", now < leavePad ? ", RT on the pad" : "");
        }
    } else if (!session && before > 0) {
        Log("%s: bamboo: the game's own minigame is over after %d try(s): normal play", wu::kName, before);
    }
    int lapsed = -1;
    wu::TakeLapsed(&lapsed);  // the next try asks again
    // The stand's prompt near: where the player is to it.
    wu::StandFeed feed;
    hi::Scene scene;
    if (!session && hi::LatestScene(&scene, 300)) {
        for (int i = 0; i < scene.count && i < hi::kMostTargets; ++i) {
            const hi::Target& t = scene.t[i];
            if (!wu::OwnStandPrompt(c, t.facts.text) || !(t.jin >= 0.0f ? t.jin <= wu::kStandNear : t.state == 1)) {
                continue;
            }
            feed.prompt = true;
            nearAt = now;
            const float facing = scene.facing[0] * t.toward[0] + scene.facing[1] * t.toward[1];
            feed.facing = scene.jinKnown && t.jin >= 0.0f && t.jin <= wu::kFaceNear && facing >= wu::kFaceCos &&
                          std::hypot(scene.velocity[0], scene.velocity[1]) <= wu::kFaceSlow;
        }
    }
    // A prompt goes off for a moment with each swing: the trigger stays the stand's for a second.
    // With the bow in hand the trigger is the bow's, stand or no stand (a minigame it might start is
    // left at once, above).
    const uint64_t bowTick = g_bowGripTick.load(std::memory_order_relaxed);
    const bool bowOut = bowTick != 0 && now - bowTick <= 200;
    const bool atStand = !bowOut && nearAt != 0 && now - nearAt <= 1000;
    const bool trigger = rightTrigger >= ai::tune::kTriggerPress;
    const bool button = pad->b;
    const bool inHand = sword.known && BladeInHand(sword);
    feed.trigger = atStand && trigger && !triggerWas;
    feed.button = button && !buttonWas;
    feed.sheathed = inHandWas && sword.known && sword.stored && !sword.moving;
    triggerWas = trigger;
    buttonWas = button;
    if (sword.known) inHandWas = inHand || (inHandWas && !feed.sheathed);
    wu::FeedStand(feed);
    if (atStand) {
        if (feed.trigger) {
            chihomura::TriggerSpent("the bamboo stand's");  // its hold is not Chi-Homura's
            Log("%s: bamboo: the right trigger at the stand: its count begins (kept from the game: no minigame)",
                wu::kName);
        }
        pad->rightTrigger = 0.0f;
        pad->y = false;
    }
    wu::StandCue cue;
    while (wu::TakeStandCue(&cue)) {
        switch (cue) {
            case wu::StandCue::Begin:
                PulseHand(0, 0.3f, 25000000);
                PulseHand(1, 0.3f, 25000000);
                break;
            case wu::StandCue::Cut:
                PulseHand(1, 0.7f, 45000000);
                jutsusound::Bamboo();
                break;
            case wu::StandCue::Last:
                PulseHand(0, 0.6f, 80000000);
                PulseHand(1, 1.0f, 120000000);
                jutsusound::Bamboo();
                break;
            case wu::StandCue::Miss:
                PulseHand(1, 0.2f, 120000000);  // long and dull: not the cut's knock
                jutsusound::Fizzle();
                break;
            case wu::StandCue::Complete:
                PulseHand(0, 0.5f, 60000000);
                PulseHand(1, 0.5f, 60000000);
                break;
            case wu::StandCue::Failed: PulseHand(1, 0.2f, 200000000); break;
        }
    }
    if (session) {
        pad->a = pad->x = pad->y = pad->b = pad->leftShoulder = false;
        pad->rightTrigger = 0.0f;
    }
    if (now < leavePad) pad->rightTrigger = 1.0f;
}

void PlayBamboo(input::GamepadState* pad, const SwordState& sword, float rightTrigger) {
    namespace wu = walkup;
    static wu::CutDetector cuts;
    static wu::SheatheGate sheathe;
    static wu::BambooRun run;
    static int pending = -1;  // the btnk asked of the game's reads, its intent open
    static wu::Strike padStrike = wu::Strike::None;
    static uint64_t padUntil = 0;
    static int strikes = 0, answered = 0, padded = 0, rejected = 0;
    const wu::Config c = wu::Current();
    const uint64_t now = GetTickCount64();
    uint64_t last[wu::kStrikes + 1];
    wu::LastStrikeReads(last);
    const bool session = c.on && c.bamboo && wu::SessionOn(last, now);
    if (wu::OwnStand(c)) {
        PlayOwnStand(pad, sword, rightTrigger, c, session, now);
        return;
    }
    // `bamboo game` (dev) from here: the game's own minigame.
    // The open intent: the game read it, or nothing did in time.
    if (pending >= 0) {
        const intents::Intent it = pending == wu::kStrikeExit ? intents::Intent::BambooExit
                                                             : intents::Intent::BambooStrike;
        int lapsed = -1;
        if (wu::Answered(pending)) {
            ++answered;
            intentlayer::End(it, intents::Result::Took, "the game's own read of it answered yes");
            pending = -1;
        } else if (wu::TakeLapsed(&lapsed)) {
            intentlayer::End(it, intents::Result::NoResult,
                             "no read of it by the game within 400 ms (the minigame may be between rounds)");
            Log("%s: bamboo: %s (%d) was not read by the game within %llu ms", wu::kName,
                wu::BtnkName(lapsed), lapsed, static_cast<unsigned long long>(wu::kLapseMs));
            pending = -1;
        }
    }
    float hand[3], q[4], forward[3], right[3];
    for (int i = 0; i < 3; ++i) hand[i] = g_handRaw[1][i].load(std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i) q[i] = g_headOrientation[i].load(std::memory_order_relaxed);
    vrmenu::Level(q, forward, right);
    const bool tracked = g_handPoseValid[1].load(std::memory_order_relaxed);
    const bool inHand = sword.known && BladeInHand(sword) && !sword.tanto;
    const bool putAway = sword.known && sword.stored && !sword.moving;
    const bool armed = session && BladeInHand(sword) && !sword.tanto;
    const wu::CutOut cut = cuts.Update(now, hand, tracked, armed, forward[0], forward[2],
                                       std::fmin(c.cut, c.bambooSpeed));
    const wu::CutVerdict verdict = session ? wu::JudgeCut(cut, c.bambooSpeed) : wu::CutVerdict::None;
    const bool sheathed = session && (sheathe.Update(now, sword.known, inHand, putAway) || pad->b);
    const wu::RunStep step =
        run.Update(now, session, verdict == wu::CutVerdict::Clean, sheathed, c.bambooCuts);
    if (step.began) {
        sheathe.Begin(now);
        strikes = answered = padded = rejected = 0;
        if (c.complete) wu::AskBackup();  // the completion waits for it
        Log("%s: bamboo: the strike runs: %d clean cut(s) of the drawn katana from %.1f m/s complete "
            "the stand (%s); sheathing the drawn katana leaves it",
            wu::kName, c.bambooCuts, c.bambooSpeed,
            c.strikes ? (wu::Hooked() && !c.pad ? "STRIKES (dev): each cut also answers a strike, the game's own reads"
                                                : "STRIKES (dev): each cut also presses a strike's pad button")
                      : "no strike is answered");
    }
    if (verdict != wu::CutVerdict::None) {
        const float d[3] = {cut.to[0] - cut.from[0], cut.to[1] - cut.from[1], cut.to[2] - cut.from[2]};
        const float midY = 0.5f * (cut.from[1] + cut.to[1]);
        const float floorY = g_floorHeight.load(std::memory_order_relaxed);
        const float headY = g_headPosition[1].load(std::memory_order_relaxed);
        const bool floorKnown = std::isfinite(floorY);
        if (verdict != wu::CutVerdict::Clean) ++rejected;
        Log("%s: bamboo: cut %d: %s, %.1f m/s (least %.1f), %.2f m in %llu ms, contact height %.2f m %s, "
            "tilt %.0f deg (0 level, 90 straight down): %s; %d of %d clean",
            wu::kName, run.Cuts() + rejected, wu::CutName(cut.strike), cut.speed, c.bambooSpeed,
            cut.path, static_cast<unsigned long long>(cut.ms),
            floorKnown ? midY + floorY : headY - midY,
            floorKnown ? "over the floor" : "under the eyes (no floor)", wu::CutTilt(d),
            wu::VerdictText(verdict), run.Cuts(), c.bambooCuts);
    }
    wu::Strike strike = wu::Strike::None;
    if (c.strikes && session && verdict == wu::CutVerdict::Clean) {
        strike = wu::StrikeFor(cut.strike, wu::Expected(last, now), c.directionOnly);
    }
    if (step.exit) strike = wu::Strike::Exit;
    if (step.done) {
        Log("%s: bamboo: all %d clean cuts made: the exit answered; %s", wu::kName, c.bambooCuts,
            c.complete ? "the stand's task is asked Complete once the strike is over"
                       : "the stand's task is NOT asked (walkup.txt bamboo nocomplete)");
    }
    if (strike != wu::Strike::None) {
        ++strikes;
        const int btnk = wu::BtnkOf(strike);
        const intents::Intent it = strike == wu::Strike::Exit ? intents::Intent::BambooExit
                                                             : intents::Intent::BambooStrike;
        char source[160];
        if (step.left) {
            std::snprintf(source, sizeof(source), "the drawn katana sheathed, or B, during the bamboo strike");
        } else if (step.done) {
            std::snprintf(source, sizeof(source), "the bamboo stand's clean cuts all made");
        } else {
            std::snprintf(source, sizeof(source), "%s (%.1f m/s, %.2f m, %llu ms)",
                          wu::CutName(cut.strike), cut.speed, cut.path,
                          static_cast<unsigned long long>(cut.ms));
        }
        intentlayer::Begin(it, source);
        const bool direct = wu::Press(btnk);
        if (direct) {
            pending = btnk;
            intentlayer::Step(it, "the game's read of it asked to answer yes");
        } else {
            ++padded;
            padStrike = strike;
            padUntil = now + kBambooPadMs;
            intentlayer::End(it, intents::Result::Pressed,
                             wu::Hooked() ? "its pad button (walkup.txt pad)" : "its pad button (no native hooks)");
        }
        Log("%s: bamboo: %s -> %s (%d, pad %s): %s", wu::kName, source, wu::BtnkName(btnk), btnk,
            wu::PadName(strike), direct ? "the game's own read answers it" : "the pad's button");
    }
    if (verdict == wu::CutVerdict::Clean) PulseHand(1, 0.6f, 40000000);
    if (step.complete) {
        if (c.complete) wu::AskComplete();
        Log("%s: bamboo: the strike is %s: %s", wu::kName, session ? "still read 3 s after the exit" : "over",
            c.complete ? "the stand's task asked Complete (the game's thread, after the save's backup)"
                       : "nothing asked (bamboo nocomplete)");
    }
    if (step.ended) {
        Log("%s: bamboo: the strike is over: %d clean cut(s) of %d, %d not accepted; %d answer(s) "
            "(%d read by the game, %d by the pad)%s",
            wu::kName, run.Cuts(), c.bambooCuts, rejected, strikes, answered, padded,
            run.Cuts() >= c.bambooCuts ? "" : " - not completed");
    }
    if (session) {
        // Each of these is one of the minigame's strikes: none from anything but a cut.
        pad->a = pad->x = pad->y = pad->b = pad->leftShoulder = false;
        pad->rightTrigger = 0.0f;
    }
    if (now < padUntil) PressStrikeButton(pad, padStrike);
}

// The game's interacts by hand (game/HandInteract.h, hand_interact.txt; off without it): a grip
// at the game's current interact, an open hand pushed at a door's, or the palms together near a
// shrine presses the game's button (Y). After the sword, the bow, the gadgets and the horse
// call, so nothing of theirs is taken; the player's own Y still reaches the game as always.
void PlayInteract(input::GamepadState* pad, const bool grips[2], const SwordState& sword,
                  bool blocked) {
    namespace hi = handinteract;
    static hi::Config config;
    static hi::Machine machine;
    static uint64_t read = 0;
    const uint64_t now = GetTickCount64();
    if (read == 0 || now - read >= 2000) {
        read = now;
        const std::wstring path = g_exeDir + L"hand_interact.txt";
        const bool exists = switches::SwitchOnAt(path);
        std::string text;
        if (exists) {
            switches::Stream file(path);
            std::getline(file, text, '\0');
        }
        const hi::Config next = hi::Parse(exists, text);
        static bool logged = false;
        if (!logged || next != config) {
            logged = true;
            char words[320];
            hi::Describe(next, words, sizeof(words));
            Log("%s: %s%s%s", hi::kName, words,
                exists ? " (hand_interact.txt)" : " (no hand_interact.txt)",
                next.on && !hi::Hooked() ? "; the game's interacts are NOT followed (no hook): "
                                           "nothing is pressed"
                                         : "");
        }
        config = next;
        hi::SetConfig(next);
    }
    if (!config.on && machine.gesture() == hi::Gesture::None) {
        return;
    }
    hi::Input in;
    in.now = now;
    hi::LatestScene(&in.scene, 300);
    // The hands in the room (metres), for the push's speed and the palms.
    static LARGE_INTEGER lastTime{};
    static float lastAt[2][3] = {};
    static bool lastKnown[2] = {false, false};
    static float smooth[2] = {0.0f, 0.0f};
    LARGE_INTEGER qpc{}, qpf{};
    QueryPerformanceCounter(&qpc);
    QueryPerformanceFrequency(&qpf);
    const float dt = lastTime.QuadPart != 0
                         ? static_cast<float>(static_cast<double>(qpc.QuadPart - lastTime.QuadPart) /
                                              static_cast<double>(qpf.QuadPart))
                         : 0.0f;
    lastTime = qpc;
    vrmenu::Hands hands;
    hands.headValid = g_headPoseValid.load(std::memory_order_relaxed);
    for (int i = 0; i < 3; ++i) hands.head[i] = g_headPosition[i].load(std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i) hands.headQ[i] = g_headOrientation[i].load(std::memory_order_relaxed);
    float forward[3], right[3];
    vrmenu::Level(hands.headQ, forward, right);
    bool anyPressed = false;
    for (int side = 0; side < 2; ++side) {
        const float squeeze = g_actionsReady ? FloatState(g_gripAction, g_handPaths[side])
                                             : (grips[side] ? 1.0f : 0.0f);
        const float trigger = g_actionsReady ? FloatState(g_triggerAction, g_handPaths[side]) : 0.0f;
        hands.grip[side] = squeeze;
        hands.trigger[side] = trigger;
        anyPressed = anyPressed || squeeze >= vrmenu::kRelease || trigger >= vrmenu::kRelease;
        in.open[side] = squeeze < vrmenu::kRelease && trigger < vrmenu::kRelease;
        in.grip[side] = grips[side];
        hands.valid[side] = g_handPoseValid[side].load(std::memory_order_relaxed);
        for (int i = 0; i < 3; ++i) hands.at[side][i] = g_handRaw[side][i].load(std::memory_order_relaxed);
        if (hands.valid[side] && lastKnown[side] && dt > 0.001f && dt < 0.25f) {
            const float moved[3] = {hands.at[side][0] - lastAt[side][0], 0.0f,
                                    hands.at[side][2] - lastAt[side][2]};
            const float cms = 100.0f * vrmenu::Dot3(moved, forward) / dt;
            smooth[side] += (cms - smooth[side]) * std::fmin(1.0f, dt / 0.05f);  // 50 ms
        } else if (!hands.valid[side]) {
            smooth[side] = 0.0f;
        }
        in.forward[side] = smooth[side];
        lastKnown[side] = hands.valid[side];
        for (int i = 0; i < 3; ++i) lastAt[side][i] = hands.at[side][i];
    }
    in.palms = !anyPressed && handsigns::TogetherAtChest(hands);
    for (int side = 0; side < 2; ++side) {
        in.low[side] = hands.valid[side] && hands.headValid
                           ? 100.0f * (hands.head[1] - hands.at[side][1])
                           : -1.0f;
    }
    {
        // walkup.txt's text-id table: the gestures the current prompt takes (all, when no row
        // names it).
        const int current = hi::Current(in.scene);
        in.allowed = current >= 0 ? walkup::GesturesFor(walkup::Current(), in.scene.t[current].facts.text)
                                  : walkup::kAllGestures;
    }
    // What the hands hold, and what of his own each grip would take instead.
    const uint64_t bowTick = g_bowGripTick.load(std::memory_order_relaxed);
    const bool bow = LeftTriggerHeld() || (bowTick != 0 && now - bowTick <= 200);
    in.busy[0] = sword.scabbard || bow || g_gadgetGrip[0].load(std::memory_order_relaxed) ||
                 ReinHeld(0);
    in.busy[1] = sword.handle || sword.tanto || g_gadgetGrip[1].load(std::memory_order_relaxed) ||
                 ReinHeld(1);
    float gadget[2];
    NearestGadgets(gadget);
    {
        std::lock_guard lock(g_reinMutex);
        const bool fresh = g_reinPoseTick != 0 && now - g_reinPoseTick <= 300;
        for (int side = 0; side < 2; ++side) {
            const float own = fresh ? g_reinPose.other[side] : -1.0f;
            in.other[side] = own < 0.0f                                 ? gadget[side]
                             : gadget[side] < 0.0f || own < gadget[side] ? own
                                                                         : gadget[side];
        }
        in.riding = fresh && g_reinPose.known && g_reinPose.riding;
    }
    in.swordOut = sword.known && (!sword.stored || sword.moving || sword.tanto);
    in.bowUp = bow;
    in.fight = InteractFight(now);
    in.blocked = blocked;
    const hi::Output out = machine.Update(config, in);
    const char* hand = out.side == 0 ? "LG" : out.side == 1 ? "RG" : "both hands";
    static bool byCall = false;  // the gesture now started its prompt by SetState: no button
    switch (out.event) {
        case hi::Event::Press:
            byCall = out.direct && hi::RequestSetState(out.target);
            if (byCall) hi::NoteTaken(out.target);
            Log("%s: %s (%s) %.0f cm from interact %llX: %s", hi::kName, hand,
                hi::GestureName(out.gesture), out.distance,
                static_cast<unsigned long long>(out.target),
                byCall ? "the game's SetState(2) asked (the walk-up's own start; no button)"
                : out.direct ? "SetState NOT available: the button instead"
                             : "the button (`pad`)");
            if (!byCall) Log("%s: %s down", hi::kName, hi::ButtonName(out.button));
            if (out.side >= 0) {
                PulseHand(out.side, 0.5f, 35000000);
            } else {
                PulseHand(0, 0.4f, 35000000);
                PulseHand(1, 0.4f, 35000000);
            }
            break;
        case hi::Event::Release:
            Log("%s: %s (%s): %s after %.2f s", hi::kName, hand, hi::GestureName(out.gesture),
                byCall ? "done" : (std::string(hi::ButtonName(out.button)) + " up").c_str(), out.held);
            byCall = false;
            break;
        case hi::Event::Refused:
            Log("%s: %s gripped %.0f cm from interact %llX: not pressed, %s", hi::kName, hand,
                out.distance, static_cast<unsigned long long>(out.target), hi::WhyText(out.why));
            break;
        case hi::Event::Dry:
            Log("%s: %s (%s) %.0f cm from interact %llX: WOULD press %s (probe without press)",
                hi::kName, hand, hi::GestureName(out.gesture), out.distance,
                static_cast<unsigned long long>(out.target), hi::ButtonName(out.button));
            break;
        case hi::Event::None: break;
    }
    for (int side = 0; side < 2; ++side) {
        if (out.inReach[side]) PulseHand(side, 0.15f, 10000000);
        if (out.takeGrip[side]) {
            (side == 0 ? pad->leftShoulder : pad->rightShoulder) = false;
        }
    }
    if (out.press && !byCall) {
        switch (out.button) {
            case hi::Button::Y: pad->y = true; break;
            case hi::Button::B: pad->b = true; break;
            case hi::Button::A: pad->a = true; break;
            case hi::Button::X: pad->x = true; break;
            case hi::Button::RT: pad->rightTrigger = 1.0f; break;
        }
    }
    // The probe: once a second while a hand is near one, what a grip would do.
    static uint64_t lastWould = 0;
    if (config.on && config.probe && now - lastWould >= 1000) {
        bool handNear = false;
        for (int k = 0; k < in.scene.count; ++k) {
            for (int side = 0; side < 2; ++side) {
                handNear = handNear || (in.scene.t[k].hand[side] >= 0.0f &&
                                in.scene.t[k].hand[side] <= 2.0f * config.reach);
            }
        }
        if (handNear) {
            lastWould = now;
            char line[2][160];
            for (int side = 0; side < 2; ++side) {
                int target = -1;
                float distance = -1.0f;
                const hi::Why why = hi::GrabWould(config, in, side, &target, &distance);
                if (target >= 0) {
                    std::snprintf(line[side], sizeof(line[side]), "%s at %llX %.0f cm", hi::WhyText(why),
                                  static_cast<unsigned long long>(in.scene.t[target].id), distance);
                } else {
                    std::snprintf(line[side], sizeof(line[side]), "%s", hi::WhyText(why));
                }
            }
            const int current = hi::Current(in.scene);
            Log("%s: a grip now: LG %s; RG %s (current: %s; palms %s, forward %.0f / %.0f cm/s)",
                hi::kName, line[0], line[1], current >= 0 ? "yes" : "none",
                in.palms ? "together" : "apart", in.forward[0], in.forward[1]);
        }
    }
}

// Takes the grips that hold the reins out of `pad`, so that nothing after this sees them.
void TakeReins(input::GamepadState* pad) {
    ReadReins();
    const reins::Config& config = g_reinConfig;
    reins::Input in;
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_reinMutex);
        if (g_reinPoseTick != 0 && now - g_reinPoseTick <= 300) {
            in.pose = g_reinPose;
        }
    }
    // The precise clock: the flick of the reins is measured over 0.15 s.
    static LARGE_INTEGER lastUpdate{};
    LARGE_INTEGER qpc{}, qpf{};
    QueryPerformanceCounter(&qpc);
    QueryPerformanceFrequency(&qpf);
    in.dt = lastUpdate.QuadPart != 0
                ? static_cast<float>(static_cast<double>(qpc.QuadPart - lastUpdate.QuadPart) /
                                     static_cast<double>(qpf.QuadPart))
                : 0.0f;
    lastUpdate = qpc;
    // The reins' grips from the analog squeeze (ReinSteer.h GripLatch): opening the hand lets
    // go of them at once, even while the grip still reads above half (bout 134). The pad's own
    // grip is kept from the game and the rest until the hand has opened past half.
    static reinsteer::GripLatch latch[2];
    static bool opening[2] = {false, false};
    const bool padGrip[2] = {pad->leftShoulder, pad->rightShoulder};
    for (int side = 0; side < 2; ++side) {
        const bool was = latch[side].held();
        const float squeeze = g_actionsReady ? FloatState(g_gripAction, g_handPaths[side])
                                             : (padGrip[side] ? 1.0f : 0.0f);
        in.grip[side] = latch[side].Update(padGrip[side] ? squeeze : 0.0f) && padGrip[side];
        if (was && !in.grip[side] && padGrip[side]) {
            opening[side] = true;  // let go by loosening: the rest of the squeeze is no press
        }
        opening[side] = opening[side] && padGrip[side];
    }
    {
        const uint64_t rideTick = g_rideTick.load(std::memory_order_acquire);
        if (rideTick != 0 && now - rideTick <= 300) {
            in.speed = g_rideSpeed.load(std::memory_order_relaxed);
        }
    }
    // The hands in the player's own frame for steering (ReinSteer.h StageToRider, bout 136):
    // about the way the head faced when the reins were taken, kept while any hand holds them.
    {
        static float facing[2] = {0.0f, -1.0f};
        static bool faced = false;
        if (!g_reins.last().any() && g_headPoseValid.load(std::memory_order_relaxed)) {
            float q[4];
            for (int i = 0; i < 4; ++i) {
                q[i] = g_headOrientation[i].load(std::memory_order_relaxed);
            }
            float fx = 0.0f, fz = 0.0f;
            if (reinsteer::HeadForward(q, &fx, &fz)) {
                facing[0] = fx;
                facing[1] = fz;
                faced = true;
            }
        }
        for (int side = 0; side < 2 && faced; ++side) {
            if (!g_handPoseValid[side].load(std::memory_order_relaxed)) {
                continue;
            }
            float at[3];
            for (int i = 0; i < 3; ++i) {
                at[i] = g_handPosition[side][i].load(std::memory_order_relaxed);
            }
            reinsteer::StageToRider(at, facing[0], facing[1], in.stage[side]);
            in.stageValid[side] = true;
        }
    }
    // What the hands already hold keeps them (the priority in Reins.h).
    SwordState sword;
    {
        std::lock_guard lock(g_swordMutex);
        if (g_swordTick != 0 && now - g_swordTick <= 200) {
            sword = g_sword;
        }
    }
    // The bow: the left grip holds it, or the player's LT reaches the game (its aim). A finger
    // resting on LT that the bow keeps from the game is no bow: before bout 239 any LT past 0.2
    // made both hands "hold the bow" and the reins refused them.
    const uint64_t ltGame = g_ltToGameTick.load(std::memory_order_relaxed);
    const bool bow = BowGripHeld() || (ltGame != 0 && now - ltGame <= 200);
    in.busy[0] = sword.scabbard || bow || g_gadgetGrip[0].load(std::memory_order_relaxed);
    in.busy[1] = sword.handle || (sword.known && !sword.stored) || bow ||
                 g_gadgetGrip[1].load(std::memory_order_relaxed);
    NearestGadgets(in.pose.gadget);
    // Getting on and off (ReinMount.h), with the reins' last update; then the reins, which
    // a grip that got him on holds without a new press.
    ReadReinMount();
    {
        reinmount::Input mount;
        mount.now = now;
        mount.riding = !in.pose.known ? -1 : in.pose.riding ? 1 : 0;
        mount.reinsHeld = config.on && g_reins.last().any();
        mount.weaponOut = (sword.known && !sword.stored) || bow;
        for (int side = 0; side < 2; ++side) {
            mount.grip[side] = padGrip[side] && !opening[side];
            mount.busy[side] = in.busy[side];
            mount.foot[side] = in.pose.foot[side];
            mount.other[side] = in.pose.other[side];
            mount.gadget[side] = in.pose.gadget[side];
        }
        g_mountOut = g_mount.Update(g_mountConfig, mount);
        const reinmount::Output& m = g_mountOut;
        const int side = m.side >= 0 && m.side < 2 ? m.side : 0;
        switch (m.event) {
            case reinmount::Event::Mount:
                Log("reins: %s took his horse's reins on foot (%.0f cm from them): %s to get on%s",
                    ReinGrip(side), mount.foot[side], reinmount::ButtonName(g_mountConfig.mount),
                    m.press ? "" : " (not pressed: too soon after the last press)");
                PulseHand(side, 0.5f, 35000000);
                break;
            case reinmount::Event::Refused:
                Log("reins: %s pressed %.0f cm from his horse's reins, but %s: not taken",
                    ReinGrip(side), mount.foot[side],
                    mount.busy[side] ? "the hand holds something"
                                     : "the sword is drawn or the bow is up");
                break;
            case reinmount::Event::Elsewhere:
                Log("reins: %s pressed %.0f cm from his horse's reins, but %.0f cm from the %s "
                    "and %.0f from a gadget: that takes it",
                    ReinGrip(side), mount.foot[side], mount.other[side],
                    side == 0 ? "scabbard" : "hilt", mount.gadget[side]);
                break;
            case reinmount::Event::Carried:
                Log("reins: %s, which got him on, holds the reins in the saddle", ReinGrip(side));
                break;
            case reinmount::Event::Retry:
                Log("reins: %s still holds his horse's reins on foot (%.0f cm from them): %s "
                    "again (press %d of %d)",
                    ReinGrip(side), mount.foot[side], reinmount::ButtonName(g_mountConfig.mount),
                    m.tries, reinmount::kTries);
                PulseHand(side, 0.3f, 20000000);
                break;
            case reinmount::Event::Armed:
                if (g_mountConfig.letGoDismount) {
                    Log("reins: held on this ride: no hand on them for %.1f s gets him off",
                        g_mountConfig.letGo);
                } else {
                    Log("reins: held on this ride; letting go drops them and the horse stands "
                        "(no dismount: `letgo` in rein_mount.txt turns that on)");
                }
                break;
            case reinmount::Event::Dismount:
                Log("reins: no hand on the reins for %.1f s: %s to get off", m.free,
                    reinmount::ButtonName(g_mountConfig.dismount));
                PulseHand(0, 0.3f, 25000000);
                PulseHand(1, 0.3f, 25000000);
                break;
            case reinmount::Event::None:
                break;
        }
        for (int s2 = 0; s2 < 2; ++s2) {
            in.carry[s2] = m.carry[s2];
        }
    }
    const reins::Output out = g_reins.Update(config, in);
    for (int side = 0; side < 2; ++side) {
        g_reinHeldTick[side].store(out.held[side] ? now : 0, std::memory_order_relaxed);
    }
    for (int side = 0; side < 2; ++side) {
        const float* at = in.pose.hand[side];
        switch (out.event[side]) {
            case reins::Event::Near:
                Log("reins: %s near the reins (%.0f cm)", ReinGrip(side), out.distance[side]);
                PulseHand(side, 0.15f, 12000000);
                break;
            case reins::Event::Took:
                Log("reins: %s TOOK the reins (%.0f cm from them, the %s rein nearest; the hand "
                    "at %.0f %.0f %.0f from the hips %.0f %.0f %.0f, horse frame cm); the grip "
                    "reaches nothing else while held",
                    ReinGrip(side), out.distance[side],
                    out.nearest[side] == 0 ? "left" : out.nearest[side] == 1 ? "right" : "bar's",
                    at[0], at[1], at[2], in.pose.hips[0], in.pose.hips[1], in.pose.hips[2]);
                PulseHand(side, 0.5f, 35000000);
                break;
            case reins::Event::Carried:
                Log("reins: %s holds the reins from getting on (%.0f cm from them)",
                    ReinGrip(side), out.distance[side]);
                break;
            case reins::Event::Gadget:
                Log("reins: %s pressed %.0f cm from the reins, past their %.0f, and %.0f cm from "
                    "a gadget: that takes it",
                    ReinGrip(side), out.distance[side], config.reach, in.pose.gadget[side]);
                break;
            case reins::Event::Busy:
                Log("reins: %s pressed %.0f cm from the reins, but the hand holds %s: not taken",
                    ReinGrip(side), out.distance[side],
                    side == 0 ? (sword.scabbard ? "the scabbard" : bow ? "the bow" : "a gadget")
                              : (sword.known && (sword.handle || !sword.stored) ? "the sword"
                                 : bow                                         ? "the bow"
                                                                               : "a gadget"));
                break;
            case reins::Event::Nearer:
                Log("reins: %s pressed %.0f cm from the reins, but %.0f cm from the %s: that "
                    "takes it",
                    ReinGrip(side), out.distance[side], in.pose.other[side],
                    side == 0 ? "scabbard" : "hilt or the tanto");
                break;
            case reins::Event::LetGo:
                Log("reins: %s let go of the reins", ReinGrip(side));
                PulseHand(side, 0.2f, 15000000);
                break;
            case reins::Event::Dismounted:
                Log("reins: %s let go of the reins: off the horse", ReinGrip(side));
                break;
            case reins::Event::Shielded:
                Log("reins: %s pressed %.0f cm from the reins (past their %.0f; the %s rein "
                    "nearest): not taken, kept from the sword and scabbard (%.0f cm from them)",
                    ReinGrip(side), out.distance[side], config.guard,
                    out.nearest[side] == 0 ? "left" : out.nearest[side] == 1 ? "right" : "bar's",
                    in.pose.other[side]);
                break;
            case reins::Event::Far:
                Log("reins: %s pressed %.0f cm from the reins (the %s rein nearest; reach %.0f, "
                    "guard %.0f): too far, not taken (the hand at %.0f %.0f %.0f from the hips "
                    "%.0f %.0f %.0f, horse frame cm)",
                    ReinGrip(side), out.distance[side],
                    out.nearest[side] == 0 ? "left" : out.nearest[side] == 1 ? "right" : "bar's",
                    config.reach, config.guard, at[0], at[1], at[2], in.pose.hips[0],
                    in.pose.hips[1], in.pose.hips[2]);
                break;
            case reins::Event::None:
                break;
        }
    }
    // Once a second while riding with a hand close: where the hands are, to place the reins.
    static uint64_t lastWhere = 0;
    const bool riding = config.on && in.pose.known && in.pose.riding;
    const bool close = (out.distance[0] >= 0.0f && out.distance[0] <= 3.0f * config.reach) ||
                       (out.distance[1] >= 0.0f && out.distance[1] <= 3.0f * config.reach);
    if (riding && close && !out.any() && now - lastWhere >= 1000) {
        lastWhere = now;
        Log("reins: riding; LG %.0f cm and RG %.0f cm from the reins (hands at %.0f %.0f %.0f "
            "and %.0f %.0f %.0f from Jin's root, hips at %.0f %.0f %.0f, horse frame cm)",
            out.distance[0], out.distance[1], in.pose.hand[0][0], in.pose.hand[0][1],
            in.pose.hand[0][2], in.pose.hand[1][0], in.pose.hand[1][1], in.pose.hand[1][2],
            in.pose.hips[0], in.pose.hips[1], in.pose.hips[2]);
    }
    pad->leftShoulder =
        pad->leftShoulder && !out.held[0] && !out.shield[0] && !g_mountOut.swallow[0] &&
        !opening[0];
    pad->rightShoulder =
        pad->rightShoulder && !out.held[1] && !out.shield[1] && !g_mountOut.swallow[1] &&
        !opening[1];
}

// steer gesture (game/ReinGesture.h): a buzz for each whip, L3 for the gallop, and a log line
// for each change of gait with its reason, and how fast the horse went in the gait it left (to
// tune the stick's trot and canter against the game's own gaits).
void SteerByGesture(const reins::Output& out, uint64_t now, uint64_t* clickAt) {
    const reingesture::Output& g = out.gesture;
    static reingesture::Gait gait = reingesture::Gait::Stand;
    static uint64_t since = 0;
    static double speedSum = 0.0;
    static int speedCount = 0;
    const float speed = g_rideSpeed.load(std::memory_order_relaxed);
    if (std::isfinite(speed) && speed >= 0.0f) {
        speedSum += speed;
        ++speedCount;
    }
    if (g.whip) {
        for (int side = 0; side < 2; ++side) {
            if (out.held[side]) {
                PulseHand(side, g.gait == reingesture::Gait::Gallop ? 0.6f : 0.35f,
                          g.gait == reingesture::Gait::Gallop ? 40000000 : 25000000);
            }
        }
    }
    if (out.click) {
        *clickAt = now == 0 ? 1 : now;
        Log("reins: gesture: %s (horse %.0f cm/s)", reingesture::ClickText(out.press), speed);
    }
    if (g.gait != gait || g.why == reingesture::Why::Took) {
        Log("reins: gesture NOW %s (was %s for %.1f s at %.0f cm/s on average): %s; %d whips "
            "since the reins were taken; stick %.2f, brake %.0f%%",
            reingesture::GaitName(g.gait), reingesture::GaitName(gait),
            since != 0 ? static_cast<double>(now - since) / 1000.0 : 0.0,
            speedCount > 0 ? speedSum / speedCount : 0.0,
            g.why != reingesture::Why::None ? reingesture::WhyText(g.why)
            : out.any()                      ? "-"
                                             : "the reins let go",
            g.whips, g.stick, g.brake * 100.0f);
        gait = g.gait;
        since = now;
        speedSum = 0.0;
        speedCount = 0;
    } else if (g.why == reingesture::Why::Top) {
        Log("reins: gesture: %s", reingesture::WhyText(g.why));
    }
}

// While the reins are held, the hands give the left stick and the gallop.
void SteerByReins(input::GamepadState* pad) {
    const reins::Output& out = g_reins.last();
    static reins::Mode lastMode = reins::Mode::Free;
    static uint64_t lastLog = 0;
    const uint64_t now = GetTickCount64();
    const float realX = pad->leftStickX, realY = pad->leftStickY;
    float x = 0.0f, y = 0.0f;
    const bool steers = reins::Reins::Stick(g_reinConfig, out, realX, realY, &x, &y);
    if (steers) {
        pad->leftStickX = x;
        pad->leftStickY = y;
    }
    // A spur (a flick of the reins, or both hands pushed forward): a buzz in the hands on
    // them, and one click of the stick (L3, the game's gallop) when the horse is not
    // galloping yet: a second click would stop it (bout 134).
    static uint64_t clickAt = 0;
    if (out.gestureOn) {
        SteerByGesture(out, now, &clickAt);
    } else if (out.spur) {
        for (int side = 0; side < 2; ++side) {
            if (out.held[side]) {
                PulseHand(side, out.click ? 0.6f : 0.3f, out.click ? 40000000 : 20000000);
            }
        }
        if (out.click) {
            clickAt = now == 0 ? 1 : now;
        }
        Log("reins: %s: %s", out.flicked ? "a flick of the reins" : "the hands pushed forward",
            out.click ? "the gallop (L3)" : "already galloping (no click)");
    }
    if (clickAt != 0 && now - clickAt < 150) {
        pad->leftThumb = true;
    }
    // A change at once (but not more than about 7 a second), and twice a second while held.
    if (out.gestureOn) {
        static uint64_t gestureLog = 0;
        if (out.any() && now - gestureLog >= 500) {
            gestureLog = now;
            const reingesture::Output& g = out.gesture;
            Log("reins: gesture %s by %s; forward %.0f cm, sideways %.0f (twist %.0f) -> steer "
                "%.2f, brake %.0f%%, %d whips; stick (%.2f,%.2f) sent as (%.2f,%.2f)%s; horse "
                "%.0f cm/s",
                reingesture::GaitName(g.gait),
                out.held[0] && out.held[1] ? "both hands"
                : out.held[0]              ? "the left hand"
                                           : "the right hand",
                g.forward, g.sideways, g.twist, g.steer, g.brake * 100.0f, g.whips, realX, realY,
                pad->leftStickX, pad->leftStickY,
                steers ? ""
                : realY < -0.5f ? " (the stick pulled back: backing up)"
                                : " (the stick to a side: the stick steers)",
                g_rideSpeed.load(std::memory_order_relaxed));
        }
        lastMode = out.mode;
    } else if ((out.mode != lastMode && now - lastLog >= 150) || (out.any() && now - lastLog >= 500)) {
        lastLog = now;
        Log("reins: %s%s; held by %s, back L %.0f R %.0f cm, sideways %.0f cm -> steer %.2f "
            "(%.0f deg), brake %.0f%%, forward %.0f cm%s; stick (%.2f,%.2f) sent as "
            "(%.2f,%.2f)%s",
            out.mode != lastMode ? "NOW " : "", reins::ModeName(out.mode),
            out.held[0] && out.held[1] ? "both hands"
            : out.held[0]              ? "the left hand"
            : out.held[1]              ? "the right hand"
                                       : "none",
            out.back[0], out.back[1], out.sideways, out.steer, out.steer * 90.0f,
            out.brake * 100.0f, out.forward, out.gallop ? " (pushed)" : "", realX, realY,
            pad->leftStickX, pad->leftStickY,
            out.reverse && steers ? " (pulled past the stop: backing up)"
            : !out.any() || steers ? ""
            : realY < -0.5f      ? " (the stick pulled back: backing up)"
                                 : " (the stick to a side: the stick steers)");
        lastMode = out.mode;
    }
}

// --- Comfort (docs/COMFORT.md, xr/Comfort.h) -----------------------------------------------
//
// turn_mode.txt: smooth turn (no file, as before) or snap turn; snap_fade.txt (or "fade" in
// turn_mode.txt): a quick fade at each snap; comfort_vignette.txt: the vignette's strength.
// Read once a second on the XR thread; everything here is XR thread only.
comfort::TurnMode g_turnMode;
comfort::Strength g_vignetteStrength = comfort::Strength::Off;
comfort::VignetteAmount g_vignetteAmount;
// The combat sting (xr/CombatFx.h, docs/COMBAT-ENTRY-FX.md): combat_fx.txt, no_combat_fx.txt.
combatfx::Settings g_combatFx;
combatfx::Sting g_sting;
float g_stingAmount = 0.0f;  // this frame's, the same for both eyes
// The peripheral cues (xr/PeripheralCues.h, docs/HUD-PERIPHERAL-CUES.md): peripheral_cues.txt,
// no_peripheral_cues.txt. This frame's lobes and low-health band, the same for both eyes.
cues::Settings g_cues;
cues::Resolved g_cueLobes;
float g_cueLow = 0.0f;

std::string ReadSmallFile(const std::wstring& path, bool* exists) {
    *exists = switches::SwitchOnAt(path);
    char text[4096] = {};  // tsushimavr_state.txt too: its writers keep every line they read
    if (*exists) {
        switches::Stream file(path, std::ios::binary);
        file.read(text, sizeof(text) - 1);  // what was read stays, ended by a 0
    }
    return text;
}

void ReadComfort() {
    static uint64_t read = 0;
    const uint64_t now = GetTickCount64();
    if (read != 0 && now - read < 1000) {
        return;
    }
    const bool first = read == 0;
    read = now;
    bool exists = false;
    const std::string turnText = ReadSmallFile(g_exeDir + L"turn_mode.txt", &exists);
    comfort::TurnMode mode = comfort::ParseTurnMode(exists, turnText);
    bool fadeFile = false;
    ReadSmallFile(g_exeDir + L"snap_fade.txt", &fadeFile);
    mode.fade = mode.fade || fadeFile;
    if (first || !comfort::Same(mode, g_turnMode)) {
        if (!mode.known) {
            Log("comfort: turn_mode.txt says neither \"smooth\" nor \"snap <degrees>\": smooth "
                "turn");
        } else if (mode.snap) {
            Log("comfort: SNAP turn, %.0f degrees a flick of the right stick (0.25 s apart)%s",
                mode.degrees, mode.fade ? ", with a quick fade" : "");
        } else {
            Log("comfort: smooth turn (the right stick turns the game's camera)");
        }
    }
    g_turnMode = mode;
    const std::string vignetteText = ReadSmallFile(g_exeDir + L"comfort_vignette.txt", &exists);
    const comfort::Strength strength = comfort::ParseVignette(exists, vignetteText);
    if (first || strength != g_vignetteStrength) {
        Log("comfort: vignette %s%s", comfort::StrengthName(strength),
            strength == comfort::Strength::Off
                ? ""
                : " (the view's edges darken while the sticks move or turn Jin)");
    }
    g_vignetteStrength = strength;
    // The combat sting: on with no file; no_combat_fx.txt or "off" in combat_fx.txt turns it off.
    bool noFx = false;
    ReadSmallFile(g_exeDir + L"no_combat_fx.txt", &noFx);
    const std::string fxText = ReadSmallFile(g_exeDir + L"combat_fx.txt", &exists);
    const combatfx::Settings fx = combatfx::Parse(exists, fxText, noFx);
    if (first || fx.on != g_combatFx.on || fx.ms != g_combatFx.ms ||
        fx.strength != g_combatFx.strength || fx.rearm != g_combatFx.rearm ||
        fx.tint[0] != g_combatFx.tint[0] || fx.tint[1] != g_combatFx.tint[1] ||
        fx.tint[2] != g_combatFx.tint[2] || fx.inner != g_combatFx.inner ||
        fx.outer != g_combatFx.outer || fx.keepBlur != g_combatFx.keepBlur ||
        fx.unknown != g_combatFx.unknown) {
        if (fx.on) {
            Log("combat fx: a fight's start gives a %.0f ms pulse at the view's edges (strength "
                "%.2f, tint %.2f %.2f %.2f, clear inside %.0f degrees, full from %.0f), once a "
                "fight: again after %.0f s without the fight flag; no haptics. The game's own "
                "radial blur %s%s",
                fx.ms, fx.strength, fx.tint[0], fx.tint[1], fx.tint[2], fx.inner, fx.outer, fx.rearm,
                fx.keepBlur ? "as it is (keep_blur)" : "held at 0 in play (\"fight blur\" lines)",
                fx.unknown ? "; combat_fx.txt has words not understood" : "");
        } else {
            Log("combat fx: off (%s): no pulse, the game's own effect as it is",
                fx.noFile ? "no_combat_fx.txt" : "combat_fx.txt");
        }
    }
    g_combatFx = fx;
    // The peripheral cues: peripheral_cues.txt (shipped), unless no_peripheral_cues.txt.
    bool noCues = false;
    ReadSmallFile(g_exeDir + L"no_peripheral_cues.txt", &noCues);
    const std::string cueText = ReadSmallFile(g_exeDir + L"peripheral_cues.txt", &exists);
    const cues::Settings cs = cues::Parse(exists, cueText, noCues);
    if (first || !cues::Same(cs, g_cues)) {
        if (cs.on) {
            Log("cues: peripheral_cues.txt ON%s: seen %s, targeted %s, hit %s, low health %s "
                "(ring %.0f-%.0f deg, strength %.2f, at most 4 lobes, alpha at most %.2f); the "
                "meter hook %d of 2; drawn in the comfort vignette's pass, the same in both eyes%s",
                cs.probe ? " as a probe (logged, nothing drawn)" : "", cs.seen ? "on" : "off",
                cs.targeted ? "on" : "off", cs.hit ? "on" : "off", cs.low ? "on" : "off", cs.inner,
                cs.outer, cs.strength, cues::kMostAlpha, sneak::NoticeHooks(),
                cs.unknown ? "; peripheral_cues.txt has words not understood" : "");
        } else {
            Log("cues: no peripheral cues (%s)",
                cs.noFile     ? "no_peripheral_cues.txt"
                : !cs.file    ? "no peripheral_cues.txt"
                : cs.offWord  ? "\"off\" in peripheral_cues.txt"
                              : "peripheral_cues.txt turns every kind or the strength to 0");
        }
    }
    g_cues = cs;
}

// Whether the image in the headset is gameplay from the head (not a menu, map or cutscene).
bool ShowingGameplay() {
    return g_frames[1].slot >= 0 && g_frames[1].view.vr;
}

// The game's time stopped in play (FreezePrompt.h): reads its time scale and the right
// controller's speed, and logs each freeze and each swing that pressed X.
freeze::Output FreezeUpdate(freeze::Prompt& prompt, bool gameplay) {
    static float lastHand[3] = {};
    static LARGE_INTEGER lastTime{};
    static float speed = NAN;
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const uint64_t ms = static_cast<uint64_t>((time.QuadPart - lastTime.QuadPart) * 1000 /
                                              frequency.QuadPart);
    float hand[3], orientation[4];
    const uint64_t handTick = HandPoseTickMs(1);
    const uint64_t now = GetTickCount64();
    if (handTick != 0 && now - handTick <= 100 && HandPose(1, hand, orientation)) {
        if (ms >= 30) {  // over a few frames: the tick's own steps are too coarse
            speed = lastTime.QuadPart != 0 && ms <= 200 ? freeze::Speed(lastHand, hand, ms) : NAN;
            std::memcpy(lastHand, hand, sizeof(lastHand));
            lastTime = time;
        }
    } else {
        speed = NAN;
        lastTime.QuadPart = 0;
    }
    const float scale = blockhit::GameTimeScale();
    const freeze::Output out = prompt.Update(scale, gameplay, speed, now);
    if (out.started) {
        Log("freeze: the game stopped its time in play (a tutorial's prompt waits for a button): "
            "X, Y, LB and LT are the game's as on a pad, and a swing of the right hand presses X "
            "(attack, toward the left stick)");
    }
    if (out.swung) {
        Log("freeze: a swing (%.1f m/s) pressed X for the game", speed);
    }
    static bool was = false;
    if (was && !prompt.frozen()) {
        Log("freeze: the game's time runs again (scale %.2f)", scale);
    }
    was = prompt.frozen();
    return out;
}

// Whether the vignette's pipeline is needed: the vignette is on, the snap's fade, or the fade
// into Jin's eyes in a cutscene (once the first one was asked for).
bool VignetteWanted() {
    return g_vignetteStrength != comfort::Strength::Off || (g_turnMode.snap && g_turnMode.fade) ||
           g_cutsceneFadeWanted.load(std::memory_order_relaxed) || kagekubi::FadeWanted() ||
           g_viewSnapFadeWanted.load(std::memory_order_relaxed) ||  // MoveFollow.h's snaps
           g_combatFx.on ||  // the combat sting, made at the start: not at the first fight
           g_cues.on ||      // the peripheral cues (peripheral_cues.txt), made at the start too
           seamless::FadeWanted() ||  // the seamless boot's fade-in (made during its black)
           tsv::fade::Wanted() ||     // the mod's fade to black as a call (xr/Fade.h)
           iaifx::EdgeWanted();       // the Iai Flash's edge pulse (game/IaiFxGame.h)
}

// Snap turn: a flick of the right stick turns the view by the step at once (the camera hook
// takes it, TakeSnapTurn), and the game never sees the stick's X, so its camera does not turn.
// Only in gameplay: in menus, the map and cutscenes the stick goes to the game as it is.
// Returns whether the stick's X is the snap's (not to be sent).
bool SnapTurnStick(float x, float y, bool gameplay, uint64_t now) {
    static comfort::SnapTurn snap;
    static bool wasActive = false;
    const bool active = g_turnMode.snap && gameplay;
    if (active && !wasActive) {
        snap.Reset();  // a stick still held from a menu must come back first
    }
    wasActive = active;
    if (!active) {
        return false;
    }
    const int direction = snap.Update(x, y, now);
    if (direction != 0) {
        g_snapPending.fetch_add(comfort::SnapRadians(direction, g_turnMode.degrees),
                                std::memory_order_relaxed);
        g_snapPendingTick.store(now, std::memory_order_relaxed);
        g_snapTick.store(now, std::memory_order_relaxed);
        PulseHand(1, 0.25f, 15000000);  // a light tick, felt with the turn
        static uint64_t lastLog = 0;
        if (now - lastLog >= 1000) {
            lastLog = now;
            Log("comfort: snap %s %.0f degrees", direction > 0 ? "right" : "left",
                g_turnMode.degrees);
        }
    }
    return true;
}

// The vignette's amount from the sticks (never the head), once a poll.
void UpdateVignette(float leftLength, float rightX, bool gameplay, uint64_t now) {
    static LARGE_INTEGER last{};
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart == 0
                         ? 0.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    last = time;
    if (!gameplay || g_vignetteStrength == comfort::Strength::Off) {
        g_vignetteAmount.Reset();
        return;
    }
    comfort::Motion motion;
    motion.move = comfort::StickMotion(leftLength);
    const uint64_t rideTick = g_rideTick.load(std::memory_order_acquire);
    if (rideTick != 0 && now - rideTick <= 200) {
        motion.move = std::fmax(motion.move,
                                comfort::RideMotion(g_rideSpeed.load(std::memory_order_relaxed)));
    }
    if (g_turnMode.snap) {
        const uint64_t snapped = g_snapTick.load(std::memory_order_relaxed);
        motion.turn = snapped != 0 && static_cast<float>(now - snapped) < comfort::kSnapTurnMs
                          ? 1.0f
                          : 0.0f;
    } else {
        motion.turn = comfort::TurnMotion(rightX);
    }
    g_vignetteAmount.Update(motion, dt);
}

// The combat sting (xr/CombatFx.h), once a poll: the game's fight flag, whether the bow is
// held, and the census when the flag rises (and 5 times a second while it is the bow's) give
// the trigger; this frame's pulse goes to both eyes (VignetteShape). Logs each fight's start.
void UpdateCombatSting(bool gameplay) {
    static LARGE_INTEGER frequency{};
    if (frequency.QuadPart == 0) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    const uint64_t now = static_cast<uint64_t>(time.QuadPart / (frequency.QuadPart / 1000));
    static uint64_t lastBow = 0;
    if (BowGripHeld()) lastBow = now;
    if (!g_combatFx.on) {
        g_stingAmount = 0.0f;
        return;
    }
    const bool flag = roommove::GameFight();
    static bool wasFlag = false;
    static uint64_t census = 0;
    static float nearest = -1.0f;
    static int attacking = 0;
    if (flag && (!wasFlag || (g_sting.bowPeriod() && now - census >= 200))) {
        census = now;
        debugtools::NearFoe foes[24];
        int everyone = 0;
        const int n = debugtools::NearFoes(foes, 24, &everyone);
        nearest = -1.0f;
        attacking = 0;
        for (int i = 0; i < n; ++i) {
            const float metres = std::hypot(foes[i].dx, foes[i].dy) / 100.0f;
            if (nearest < 0.0f || metres < nearest) nearest = metres;
            attacking += foes[i].attacking ? 1 : 0;
        }
    }
    wasFlag = flag;
    combatfx::Inputs in;
    in.gameplay = gameplay;
    in.flag = flag;
    in.bowRecent = lastBow != 0 && now - lastBow <= combatfx::kBowMs;
    in.enemyNear = attacking > 0 || (nearest >= 0.0f && nearest <= combatfx::kEnemyNear);
    const combatfx::Event event = g_sting.Update(in, now, g_combatFx.rearm);
    static uint64_t lastSaid = 0;
    if (event == combatfx::Event::Fired) {
        Log("combat fx: a fight starts (the game's fight flag%s; nearest census enemy %.1f m, %d "
            "attacking): the edge pulse, %.0f ms",
            in.bowRecent ? ", the bow held but an enemy near" : "", nearest, attacking,
            g_combatFx.ms);
    } else if (event != combatfx::Event::None && now - lastSaid >= 5000) {
        lastSaid = now;
        Log("combat fx: the fight flag rose, no pulse: %s",
            event == combatfx::Event::Bow
                ? "the bow is held and no census enemy is near (the flag rises with the bow)"
            : event == combatfx::Event::Debounced
                ? "one was given this fight (again after the flag is down for the rearm)"
                : "not in play (a cutscene or a menu)");
    }
    g_stingAmount =
        gameplay ? g_sting.Amount(now, g_combatFx.ms) * g_combatFx.strength : 0.0f;
}

// The peripheral cues (xr/PeripheralCues.h, docs/HUD-PERIPHERAL-CUES.md 6), once a poll: the
// sources from their hooks (game/ThreatCues.h), each turned into a direction from the head of the
// image the headset shows (its camera's rows: forward, left, up, position), followed over time,
// merged into at most four lobes; and the low-health band. The same lobes go to both eyes
// (VignetteShape). Logs each cue's start (one line a kind a second at most), and every 10 s while
// any ran.
void UpdatePeripheralCues(bool gameplay) {
    static cues::Engine engine;
    static cues::HitTracker hits;
    static bool running = false;
    const uint64_t now = GetTickCount64();
    const capture::RenderedView& view = g_frames[1].view;
    if (!g_cues.on || !gameplay || !view.cameraKnown) {
        if (running) {
            engine.Reset();
            hits.Forget();
        }
        running = false;
        g_cueLobes = cues::Resolved();
        g_cueLow = 0.0f;
        return;
    }
    running = true;
    const float* cam = view.camera;  // rows: forward, left, up, position (cm)
    // From the head, cm: x right, y up, z forward; `lift` cm over the place (a person's feet).
    const auto fromHead = [&](const float at[3], float lift, cues::Observation* o) {
        const float d[3] = {at[0] - cam[12], at[1] - cam[13], at[2] + lift - cam[14]};
        o->x = -(d[0] * cam[4] + d[1] * cam[5] + d[2] * cam[6]);
        o->y = d[0] * cam[8] + d[1] * cam[9] + d[2] * cam[10];
        o->z = d[0] * cam[0] + d[1] * cam[1] + d[2] * cam[2];
    };
    static uint64_t lastSaid[cues::kKinds] = {};
    static int unsaid = 0;
    const auto say = [&](cues::Kind kind) {
        uint64_t& last = lastSaid[static_cast<int>(kind)];
        if (last != 0 && now - last < 1000) {
            ++unsaid;
            return false;
        }
        last = now;
        return true;
    };
    const auto bearing = [](const cues::Observation& o, float* right, float* up, float* metres) {
        cues::Bearing(o.x, o.y, o.z, right, up);
        *metres = std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z) / 100.0f;
    };
    static threatcues::Snapshot snap;  // large: not on the stack
    threatcues::Take(&snap, now);
    bool started = false;
    float right = 0.0f, up = 0.0f, metres = 0.0f;
    // Seen: each onlooker filling his meter for the samurai, within kSeenFarthestM.
    for (int i = 0; i < snap.seen; ++i) {
        const threatcues::Source& s = snap.seenBy[i];
        cues::Observation o;
        o.kind = cues::Kind::Seen;
        o.key = s.who;
        o.value = s.value;
        fromHead(s.at, 150.0f, &o);
        bearing(o, &right, &up, &metres);
        if (metres > cues::kSeenFarthestM) continue;
        const cues::Kind kind = engine.Observe(o, now, &started);
        if (started && say(kind)) {
            Log("cues: %s by %llX at %.0f deg %s, %.0f deg %s, %.1f m (meter %.2f)",
                kind == cues::Kind::Spotted ? "SPOTTED" : "SEEN",
                static_cast<unsigned long long>(s.who), std::fabs(right),
                right >= 0.0f ? "right" : "left", std::fabs(up), up >= 0.0f ? "above" : "below",
                metres, s.value);
        }
    }
    // Targeted: the game's ring of attacks on him, and hit windows opening near him.
    for (int i = 0; i < snap.attackers; ++i) {
        const threatcues::Source& s = snap.attacker[i];
        cues::Observation o;
        o.kind = cues::Kind::Targeted;
        o.key = s.who;
        o.edge = s.edge;
        fromHead(s.at, 120.0f, &o);
        engine.Observe(o, now, &started);
        if (started && say(cues::Kind::Targeted)) {
            bearing(o, &right, &up, &metres);
            Log("cues: TARGETED by %llX at %.0f deg %s, %.1f m (%s)",
                static_cast<unsigned long long>(s.who), std::fabs(right),
                right >= 0.0f ? "right" : "left", metres,
                s.edge ? "his hit window opened" : "in the game's ring of attacks, not waiting");
        }
    }
    // Arrows in flight at him.
    for (int i = 0; i < snap.arrows; ++i) {
        const threatcues::Source& s = snap.arrow[i];
        cues::Observation o;
        o.kind = cues::Kind::Arrow;
        o.key = s.who;
        o.value = s.value;
        fromHead(s.at, 0.0f, &o);
        engine.Observe(o, now, &started);
        if (started && say(cues::Kind::Arrow)) {
            bearing(o, &right, &up, &metres);
            Log("cues: ARROW at %.0f deg %s, %.1f m, %.2f s to land", std::fabs(right),
                right >= 0.0f ? "right" : "left", metres, s.value);
        }
    }
    // Hit: the health dropping; the attacker of the last hit with damage gives the side, at his
    // place when it started (a fixed place: the blood slides round the rim as the head turns).
    static uint64_t hitNo = 0, hitAt = 0;
    static bool hitKnown = false;
    static float hitPlace[3] = {};
    static float hitStrength = 0.0f;
    const cues::HitEvent hit = hits.Update(snap.jin, snap.health, snap.most, now);
    if (hit.started) {
        ++hitNo;
        hitAt = now;
        hitKnown = snap.hitByRead && snap.hitTick != 0 && now - snap.hitTick <= 1000;
        if (hitKnown) std::memcpy(hitPlace, snap.hitByAt, sizeof(hitPlace));
    }
    if (hit.started || hit.grew) hitStrength = hit.strength;
    if (hitNo != 0 && now - hitAt < static_cast<uint64_t>(cues::kHitEndMs)) {
        cues::Observation o;
        o.kind = cues::Kind::Hit;
        o.key = hitNo;
        o.known = hitKnown;
        o.value = hitStrength;
        o.edge = hit.started;
        if (hitKnown) fromHead(hitPlace, 120.0f, &o);
        engine.Observe(o, now, &started);
        if (started) {
            bearing(o, &right, &up, &metres);
            if (hitKnown) {
                Log("cues: HIT from %.0f deg %s by %llX (health %.1f of %.0f, down %.1f; blood "
                    "strength %.2f)",
                    std::fabs(right), right >= 0.0f ? "right" : "left",
                    static_cast<unsigned long long>(snap.hitBy), snap.health, snap.most,
                    hit.damage, hit.strength);
            } else {
                Log("cues: HIT, no attacker read (health %.1f of %.0f, down %.1f): blood on both "
                    "sides, strength %.2f",
                    snap.health, snap.most, hit.damage, hit.strength);
            }
        }
    }
    // Warded: a hit Gofu's ward took (game/jutsu/GofuGame.h): no blood, a white flash from the side of
    // its attacker (the hit on the onryō noted by the hit path, as the blood's).
    static uint32_t wardSeen = 0;
    static uint64_t wardNo = 0, wardAt = 0;
    static bool wardKnown = false;
    static float wardPlace[3] = {};
    const uint32_t warded = gofu::WardedCount();
    if (warded != wardSeen) {
        const bool fresh = wardSeen != 0 || warded == 1;
        wardSeen = warded;
        if (fresh) {
            ++wardNo;
            wardAt = now;
            wardKnown = snap.hitByRead && snap.hitTick != 0 && now - snap.hitTick <= 1000;
            if (wardKnown) std::memcpy(wardPlace, snap.hitByAt, sizeof(wardPlace));
        }
    }
    if (wardNo != 0 && now - wardAt < static_cast<uint64_t>(cues::kWardedEndMs)) {
        cues::Observation o;
        o.kind = cues::Kind::Warded;
        o.key = wardNo;
        o.known = wardKnown;
        o.edge = now == wardAt;
        if (wardKnown) fromHead(wardPlace, 120.0f, &o);
        engine.Observe(o, now, &started);
        if (started && say(cues::Kind::Warded)) {
            bearing(o, &right, &up, &metres);
            Log("cues: WARDED (Gofu took a hit)%s%.0f deg %s", wardKnown ? " from " : ", no attacker read: both sides",
                wardKnown ? std::fabs(right) : 0.0f, wardKnown ? (right >= 0.0f ? "right" : "left") : "");
        }
    }
    cues::Lobe lobes[64];
    const int n = engine.Lobes(now, g_cues, lobes, 64);
    g_cueLobes = cues::Resolve(lobes, n);
    engine.NoteResolved(g_cueLobes);
    g_cueLow = g_cues.low && snap.jin && snap.most > 0.0f
                   ? cues::LowAmount(snap.health / snap.most, now)
                   : 0.0f;
    // Every 10 s while any ran.
    static uint64_t summary = 0;
    static bool lowSeen = false;
    lowSeen = lowSeen || g_cueLow > 0.0f;
    if (summary == 0) summary = now;
    if (now - summary >= 10000) {
        summary = now;
        const cues::Stats st = engine.TakeStats();
        int total = 0;
        for (int k = 0; k < cues::kKinds; ++k) total += st.started[k];
        if (total > 0 || lowSeen) {
            Log("cues: the last 10 s: seen %d, spotted %d, targeted %d, arrows %d, hits %d, warded %d; at "
                "most %d lobes at once, %d merged, %d left out; low health %s; %d start lines "
                "not logged%s",
                st.started[0], st.started[1], st.started[2], st.started[3], st.started[4], st.started[5],
                st.mostLobes, st.merged, st.dropped, lowSeen ? "beat" : "not reached", unsaid,
                g_cues.probe ? " (probe: nothing drawn)" : "");
        }
        unsaid = 0;
        lowSeen = false;
    }
}

// What the vignette pass draws this frame.
comfort::Shape VignetteShape() {
    float fade = 0.0f;
    if (g_turnMode.snap && g_turnMode.fade) {
        const uint64_t snapped = g_snapTick.load(std::memory_order_relaxed);
        if (snapped != 0) {
            fade = comfort::SnapFade(static_cast<float>(GetTickCount64() - snapped));
        }
    }
    const uint64_t viewSnapped = g_viewSnapTick.load(std::memory_order_relaxed);
    if (viewSnapped != 0) {  // the mod's own snap (MoveFollow.h): its fade, always
        fade = std::fmax(fade, comfort::SnapFade(static_cast<float>(GetTickCount64() - viewSnapped)));
    }
    const uint64_t eyes = g_cutsceneEyesTick.load(std::memory_order_relaxed);
    if (eyes != 0) {
        fade = std::fmax(fade, cutscenepov::EntryFade(static_cast<float>(GetTickCount64() - eyes)));
    }
    fade = std::fmax(fade, kagekubi::FadeNow());  // Kage-Kubi's black-out (KageKubi.h Fade)
    fade = std::fmax(fade, seamless::FadeNow());  // the seamless boot's black and fade-in
    fade = std::fmax(fade, tsv::fade::Now());       // fade::ToBlack (xr/Fade.h): the spirit start
    const comfort::Shape shape =
        comfort::ShapeFor(g_vignetteStrength, g_vignetteAmount.amount(), fade);
    // The combat sting (xr/CombatFx.h) over it, the same in both eyes.
    comfort::Shape stung = comfort::WithSting(shape, g_combatFx.inner, g_combatFx.outer,
                                              g_stingAmount, g_combatFx.tint);
    // The Iai Flash's edge pulse (game/IaiFx.h): the same ring in its pale steel, a quarter of a
    // second, in place of the sting while it is the stronger.
    {
        float tint[3] = {}, inner = 0.0f, outer = 0.0f;
        const float iai = iaifx::EdgePulse(tint, &inner, &outer);
        if (iai > stung.sting) stung = comfort::WithSting(shape, inner, outer, iai, tint);
    }
    // The peripheral cues over both (xr/PeripheralCues.h), the same in both eyes.
    if (!g_cues.on || g_cues.probe) return stung;
    return cues::Apply(stung, g_cueLobes, g_cueLow, g_cues);
}

// The frustum an eye's image is shown with, as the projection layer is given it (the frame
// loop): its own eye's in stereo, and in mono the union of both eyes' for the one image.
vignette::Frustum ShownFrustum(const XrView* views, uint32_t eye, bool stereo) {
    XrFovf fov = views[eye].fov;
    if (!stereo) {
        fov.angleLeft = std::min(views[0].fov.angleLeft, views[1].fov.angleLeft);
        fov.angleRight = std::max(views[0].fov.angleRight, views[1].fov.angleRight);
        fov.angleDown = std::min(views[0].fov.angleDown, views[1].fov.angleDown);
        fov.angleUp = std::max(views[0].fov.angleUp, views[1].fov.angleUp);
    }
    vignette::Frustum frustum;
    frustum.left = std::tan(fov.angleLeft);
    frustum.right = std::tan(fov.angleRight);
    frustum.up = std::tan(fov.angleUp);
    frustum.down = std::tan(fov.angleDown);
    return frustum;
}

// The controller overlay (controller_overlay.txt, render/ControllerOverlay.h): the player's
// own presses on both controllers, before anything here takes or adds one, for the window.
void ReadControllerOverlay() {
    if (!capture::ControllerOverlayOn()) {
        return;
    }
    controlleroverlay::Inputs inputs;
    inputs.valid = true;
    for (int side = 0; side < 2; ++side) {
        const XrPath hand = g_handPaths[side];
        controlleroverlay::Hand& h = inputs.hands[side];
        h.primary = BoolState(side == 0 ? g_xAction : g_aAction, hand);
        h.secondary = BoolState(side == 0 ? g_yAction : g_bAction, hand);
        h.menu = side == 0 && BoolState(g_menuAction, hand);
        h.stickClick =
            BoolState(side == 0 ? g_leftStickClickAction : g_rightStickClickAction, hand);
        h.stickTouch = BoolState(g_leftStickTouchAction, hand);  // bound on both hands
        h.restTouch = BoolState(g_leftRestTouchAction, hand);    // bound on both hands
        h.trigger = FloatState(g_triggerAction, hand);
        h.grip = FloatState(g_gripAction, hand);
        const XrVector2f stick = VectorState(g_stickAction, hand);
        h.stickX = stick.x;
        h.stickY = stick.y;
    }
    capture::SetControllerInputs(controlleroverlay::Pack(inputs));
}

// --- PSVR2 Sense controllers (game/SenseControls.h, docs/PSVR2.md) -----------------------------
//
// Every 2 s: controller.txt, handedness.txt and no_sense_fixes.txt, and Auto's look at the names
// (the OpenXR system and runtime, the bound sources, resolution.txt's launcher pick). Publishes
// whether the Sense fixes act (g_senseFixes) and the hand the draw follows (g_drawHand), and
// logs each change in one line. EXPERIMENTAL: no PSVR2 in-house.
void UpdateSense(uint64_t now) {
    static uint64_t readAt = 0;
    static int saidFixes = -1, saidHand = -1, saidSense = -1;
    if (readAt != 0 && now - readAt < 2000) {
        return;
    }
    readAt = now;
    bool exists = false;
    const std::string controllerText = switches::SwitchText(g_exeDir, sense::kControllerFile, &exists);
    const sense::Pick pick = sense::ParsePick(exists, controllerText);
    bool resolutionThere = false;
    const std::string resolution = ReadSmallFile(g_exeDir + L"resolution.txt", &resolutionThere);
    const char* why = "";
    const bool detected = sense::DetectSense(g_xrSystemName, g_xrRuntimeName, g_boundSourceNames,
                                             resolution, &why);
    const bool isSense = pick == sense::Pick::Sense || detected;
    g_senseControllers.store(isSense, std::memory_order_relaxed);  // thumb sense: the stick
    const bool stopped = switches::SwitchOn(g_exeDir, sense::kNoFixesFile);
    const bool fixes = isSense && !stopped;
    bool handThere = false;
    const std::string handText = switches::SwitchText(g_exeDir, sense::kHandednessFile, &handThere);
    const sense::Hand handPick = sense::ParseHand(handThere, handText);
    const sense::Hand hand = sense::Effective(handPick, fixes);
    g_senseFixes.store(fixes, std::memory_order_relaxed);
    g_drawHand.store(static_cast<int>(hand), std::memory_order_relaxed);
    if (saidSense != (isSense ? 1 : 0) || saidFixes != (fixes ? 1 : 0)) {
        saidSense = isSense ? 1 : 0;
        saidFixes = fixes ? 1 : 0;
        Log("sense: the controllers are %s (controller.txt %s; Auto: %s; system \"%s\"): the PSVR2 "
            "fixes %s",
            isSense ? "taken to be PSVR2 Sense controllers" : "not taken to be PSVR2 Sense controllers",
            sense::PickName(pick), why, g_xrSystemName,
            fixes ? "ACT (a held katana's grip lets go under 0.2 for 120 ms, touch buzzes need a squeeze, "
                    "Auto handedness is Right)"
            : isSense ? "do NOT act (no_sense_fixes.txt)"
                      : "do not act (nothing changes)");
    }
    if (saidHand != static_cast<int>(hand)) {
        saidHand = static_cast<int>(hand);
        Log("sense: the katana's draw follows %s (handedness.txt %s%s)",
            hand == sense::Hand::Right  ? "the right hand only: the left grip at the hip takes the scabbard"
            : hand == sense::Hand::Left ? "the left hand only: the right grip does not take the hilt in its scabbard"
                                        : "whichever hand grips the hilt, as before",
            sense::HandName(handPick), handPick == sense::Hand::Auto && fixes ? ", Right on Sense" : "");
    }
}

// --- The VR menu (game/VrMenu.h, docs/VR-MENU.md) ------------------------------------------
//
// The motion controls guide in front of the player: it opens by itself once (FirstOpen) or on a
// sign's ask (hand_signs.txt "guide"); the prayer clap (both grips and both triggers, the
// controllers together in front of the chest, held 0.3 s) no longer opens it, it is the seal
// stance's (game/HandSigns.h); the clap or B closes it. While it is open the game gets a neutral pad (the menu
// button still reaches it, so the player can pause the game too): the game is not paused by
// the mod, Jin just stands. no_vr_menu.txt turns it off (the launcher's "Motion controls guide
// in game"). XR thread only: PollActions updates it, the eyes' drawing reads it.
vrmenu::Menu g_vrMenu;
vrmenu::Ray g_vrMenuRay[2];  // the pointers this frame (none while it is closed)
bool g_vrMenuWanted = false;  // opened once: its pipeline is made (MakePipelines)
// The first opening (game/VrMenu.h FirstOpen, docs/FIRST-RUN-PLAN.md step 2): guide_seen=1 in
// tsushimavr_state.txt (read once), the prologue behind the player (20 minutes of play in all,
// played_s= in the same file), and 5 s of play in this start.
vrmenu::FirstOpen g_firstOpen;
bool g_guideSeen = false;

void ReadGuideSeen() {
    static bool read = false;
    if (read) {
        return;
    }
    read = true;
    bool exists = false;
    const std::string text = ReadSmallFile(g_exeDir + vrmenu::kStateFile, &exists);
    g_guideSeen = vrmenu::GuideSeenFromText(text);
    g_firstOpen.Start(vrmenu::PlayedFromText(text));
    if (g_guideSeen) {
        Log("vr menu: first opening off (guide_seen=1 in tsushimavr_state.txt)");
    } else {
        Log("vr menu: first opening waits until the prologue is behind the player: %.0f of %.0f "
            "min of play so far (played_s= in tsushimavr_state.txt), then 5 s of play",
            g_firstOpen.total() / 60.0f, vrmenu::kPrologueS / 60.0f);
    }
}

// The play so far (played_s=), the file's other lines kept: every minute of play, and as the
// guide opens by itself.
void SavePlayed(float seconds) {
    const std::wstring path = g_exeDir + vrmenu::kStateFile;
    bool exists = false;
    const std::string text = vrmenu::WithPlayed(ReadSmallFile(path, &exists), seconds);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    static bool said = false;
    if (!file || !said) {
        said = true;
        Log("vr menu: %.0f s of play saved in tsushimavr_state.txt%s", seconds,
            file ? " (each minute from here, logged once)" : " (FAILED to write)");
    }
}

// Don't show again: guide_seen=1 saved, the file's other lines kept.
void SaveGuideSeen() {
    g_guideSeen = true;
    const std::wstring path = g_exeDir + vrmenu::kStateFile;
    bool exists = false;
    const std::string text = vrmenu::WithGuideSeen(ReadSmallFile(path, &exists));
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    Log("vr menu: guide_seen=1 saved in tsushimavr_state.txt%s", file ? "" : " (FAILED to write)");
}
bool g_vrMenuTried = false;

// The prayer pose (game/PrayerPose.h): while the menu is open, Jin's hands are held together
// at his chest instead of following the controllers. XR thread only: UpdateVrMenu eases it,
// the hands' poses (PollActions) are moved to it, so everything that follows the hands (his
// arms first) sees the pose. The clap and the menu read the controllers (g_handRaw).
// no_prayer_pose.txt or the word "off" in prayer_pose.txt turns it off.
prayerpose::Ease g_prayerEase;
prayerpose::Config g_prayerConfig;
float g_prayerShare = 0.0f;
float g_prayerForward[3] = {0.0f, 0.0f, -1.0f};  // the head's level heading at the opening

void ReadPrayerPose() {
    static uint64_t last = 0;
    static bool first = true;
    const uint64_t now = GetTickCount64();
    if (!first && now - last < 1000) {
        return;
    }
    last = now;
    bool offFile = false, wordsFile = false;
    ReadSmallFile(g_exeDir + L"no_prayer_pose.txt", &offFile);
    const std::string words = ReadSmallFile(g_exeDir + L"prayer_pose.txt", &wordsFile);
    const prayerpose::Config next = prayerpose::Parse(offFile, words);
    if (first || next.on != g_prayerConfig.on || next.down != g_prayerConfig.down ||
        next.ahead != g_prayerConfig.ahead || next.apart != g_prayerConfig.apart ||
        next.tilt != g_prayerConfig.tilt || next.ease != g_prayerConfig.ease) {
        if (next.on) {
            Log("prayer pose: ON (patched together: Jin's hands held in prayer while the VR "
                "menu is open, %.0f cm under the eyes, %.0f cm ahead, %.0f cm apart, fingers "
                "%.0f deg forward, eased over %.2f s; the game's own gesture is not used)",
                100.0f * next.down, 100.0f * next.ahead, 100.0f * next.apart, next.tilt,
                next.ease);
        } else {
            Log("prayer pose: OFF (%s): his hands follow the controllers while the menu is open",
                offFile ? "no_prayer_pose.txt" : "\"off\" in prayer_pose.txt");
        }
    }
    first = false;
    g_prayerConfig = next;
}

// Once an input frame, after the menu: eases the pose in while the menu is open and out
// after it closes.
void UpdatePrayerPose(const vrmenu::Output& out, const float headQ[4], float dt) {
    ReadPrayerPose();
    if (out.event == vrmenu::Event::Opened) {
        float right[3];
        vrmenu::Level(headQ, g_prayerForward, right);
    }
    // Only when the player clapped it open: the guide's own first opening came while the
    // hands held weapons, and pulled them together (bout 165).
    const bool want = g_vrMenu.open() && !g_vrMenu.first() && g_prayerConfig.on;
    const bool was = g_prayerEase.Active();
    g_prayerShare = g_prayerEase.Update(want, dt, g_prayerConfig.ease);
    if (want && out.event == vrmenu::Event::Opened) {
        Log("prayer pose: in (%.2f s)", g_prayerConfig.ease);
    } else if (was && !g_prayerEase.Active()) {
        Log("prayer pose: out, the hands follow the controllers again");
    }
}

// The hand's pose moved toward the prayer pose by its share (stage space, after reach.txt's
// scale, which the pose gets too: it is on the player's own body, as the hands are).
void ApplyPrayerPose(int hand, const float head[3], float reach, float position[3],
                     float orientation[4]) {
    if (!(g_prayerShare > 0.0f)) {
        return;
    }
    float target[3], targetQ[4];
    prayerpose::Target(hand, head, g_prayerForward, g_prayerConfig, target, targetQ);
    float scaled[3] = {target[0], target[1], target[2]};
    if (reach != 1.0f) {
        autocal::ApplyReach(head, target, reach, scaled);
    }
    prayerpose::Blend(position, orientation, scaled, targetQ, g_prayerShare, position,
                      orientation);
}

bool VrMenuEnabled() {
    static bool enabled = true;
    static uint64_t last = 0;
    static bool first = true;
    const uint64_t now = GetTickCount64();
    if (first || now - last >= 1000) {
        last = now;
        const std::wstring path = g_exeDir + L"no_vr_menu.txt";
        const bool next = !switches::SwitchOnAt(path);
        if (first || next != enabled) {
            Log("vr menu: %s", next ? "ON (opens by itself once; the prayer clap no longer "
                                      "opens it, it is the seal stance's; the clap or B closes it)"
                                    : "OFF (no_vr_menu.txt)");
        }
        first = false;
        enabled = next;
    }
    return enabled;
}

// What keeps the hands busy now: a clap then is no clap.
vrmenu::Busy VrMenuBusy() {
    vrmenu::Busy busy;
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_swordMutex);
        if (g_swordTick != 0 && now - g_swordTick <= 200 && g_sword.known) {
            busy.sword = !g_sword.stored || g_sword.moving || g_sword.handle;
        }
    }
    {
        std::lock_guard lock(g_vrBowMutex);
        if (g_vrBowDrawTick != 0 && now - g_vrBowDrawTick <= 200) {
            busy.bow = g_vrBowDraw.bow || g_vrBowDraw.stage != vrbow::Stage::Idle;
        }
    }
    const uint64_t bowGrip = g_bowGripTick.load(std::memory_order_relaxed);
    busy.bow = busy.bow || (bowGrip != 0 && now - bowGrip <= 200);
    for (int side = 0; side < 2; ++side) {
        busy.gadget = busy.gadget || g_gadgetHeld[side].load(std::memory_order_relaxed) !=
                                         static_cast<int>(torsogadgets::Item::None);
        const uint64_t rein = g_reinHeldTick[side].load(std::memory_order_relaxed);
        busy.reins = busy.reins || (rein != 0 && now - rein <= 300);
    }
    float fill = 0.0f, alpha = 0.0f;
    bool skipping = false;
    busy.skip = cutsceneskip::Ring(&fill, &alpha, &skipping) || cutsceneskip::Skipping();
    return busy;
}

// A hand's pointer for the VR menu: the aim pose (its -Z along the index, its origin moved to
// the fingertip), or the grip pose when the aim pose is not tracked. OpenXR space, not
// reach-scaled: the panel is placed from the raw head.
vrmenu::Ray PointerRay(int hand, XrTime time) {
    const XrSpace spaces[2] = {g_aimSpace[hand], g_handSpace[hand]};
    const float tips[2] = {vrmenu::kAimTip, vrmenu::kGripTip};
    for (int k = 0; k < 2; ++k) {
        if (spaces[k] == XR_NULL_HANDLE || time == 0) {
            continue;
        }
        XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
        const XrResult result = xrLocateSpace(spaces[k], g_space, time, &location);
        if (XR_FAILED(result) ||
            !(location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
            !(location.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
            continue;
        }
        const float at[3] = {location.pose.position.x, location.pose.position.y,
                             location.pose.position.z};
        const float turn[4] = {location.pose.orientation.x, location.pose.orientation.y,
                               location.pose.orientation.z, location.pose.orientation.w};
        return vrmenu::RayFromPose(at, turn, tips[k]);
    }
    return vrmenu::Ray();
}

bool g_guideAsk = false;  // the hand signs' "guide" spell: open the guide next frame

// The first-run controls card (game/ControlsCard.h): shown on the Settings page while
// g_cardShowing, by itself once or by the page's Tips row (controlscard::kRowShow).
std::atomic<bool> g_cardShowing{false};
std::atomic<bool> g_cardAsked{false};  // asked to open; not yet seen up

// controls_card_seen=1 saved, the state file's other lines kept.
void SaveCardSeen(const char* why) {
    const std::wstring path = g_exeDir + vrmenu::kStateFile;
    bool exists = false;
    const std::string text = vrmenu::WithValue(ReadSmallFile(path, &exists), controlscard::kSeenKey, "1");
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    Log("controls card: controls_card_seen=1 saved in tsushimavr_state.txt (%s)%s", why,
        file ? "" : " (FAILED to write)");
}

// The in-game VR menu's Settings page (ingamemenu::AddPage): the switches that work in VR now.
ingamemenu::PageContent InGameSettingsPage() {
    ingamemenu::PageContent page;
    if (g_cardShowing.load(std::memory_order_relaxed)) {
        page.title = controlscard::kTitle;
        page.lines = controlscard::Lines(g_senseFixes.load(std::memory_order_relaxed));
        page.rows.push_back({"card_done", controlscard::kRowDone, true, false, false});
        return page;
    }
    page.title = ingamemenu::kPageSettings;
    page.lines.push_back("More settings: the launcher's Settings, and Game > Options.");
    page.lines.push_back(ingamemenu::Current().mode == ingamemenu::ButtonMode::Vr
                             ? "Menu button: this menu (menu_button.txt vr)."
                             : "Menu button: the game's START (menu_button.txt).");
    // One word a button (InGameMenu.h OneWord): Controls (the controls guide), Debug (the debug
    // panel shown or hidden), Tips (the first-run card again).
    page.rows.push_back({"guide", ingamemenu::kSettingsControls, true, false, false});
    page.rows.push_back({"debug", ingamemenu::kSettingsDebug, true, false, false});
    page.rows.push_back({"card", controlscard::kRowShow, true, false, false});
    // Pictures before words (game/MenuArt.h, InGameMenu.h grid): the rows on the right, a picture of
    // each under the lines, its line under them while its row is lit.
    page.side = true;
    const struct {
        const char* row;
        const char* icon;
        const char* caption;
        const char* detail;
    } kCells[] = {{"guide", "controls", ingamemenu::kSettingsControls, "Controls: every control, page by page."},
                  {"debug", "debug", ingamemenu::kSettingsDebug, "Debug: the debug panel, shown or hidden."},
                  {"card", "tips", controlscard::kRowShow, "Tips: the first card again."}};
    for (const auto& k : kCells) {
        ingamemenu::GridCell cell;
        cell.icon = k.icon;
        cell.caption = k.caption;
        cell.row = k.row;
        cell.detail = k.detail;
        page.grid.push_back(cell);
    }
    return page;
}

bool InGameSettingsRow(const std::string& id, std::string* status) {
    if (id == "guide") {
        g_guideAsk = true;  // UpdateVrMenu opens it next frame (the XR thread: PollActions)
        ingamemenu::Close("Settings: the controls guide");
        return true;
    }
    if (id == "card") {
        g_cardShowing.store(true, std::memory_order_relaxed);
        Log("controls card: shown again (Settings, Tips)");
        return true;
    }
    if (id == "card_done") {
        g_cardShowing.store(false, std::memory_order_relaxed);
        Log("controls card: Done (back to Settings)");
        return true;
    }
    if (id == "debug") {
        debugpanellayer::ToggleShown();
        *status = "The debug panel is shown or hidden (both stick clicks do it too).";
        return true;
    }
    return false;
}

// The first-run controls card (game/ControlsCard.h): once, after 20 s of play with the hands free,
// the in-game menu opens on the Settings page with the card up; controls_card_seen=1 is saved as
// it is asked. The card goes back to Settings once the menu has been up and is closed.
void UpdateControlsCard(vrmenu::Input& in, bool all, float dt) {
    static bool read = false, seen = false;
    static controlscard::FirstCard first;
    if (!read) {
        read = true;
        bool exists = false;
        seen = controlscard::SeenFromText(ReadSmallFile(g_exeDir + vrmenu::kStateFile, &exists));
        const bool stopped = switches::SwitchOn(g_exeDir, controlscard::kSwitchFile);
        Log("controls card: %s", seen      ? "already shown (controls_card_seen=1 in tsushimavr_state.txt)"
                                 : stopped ? "not shown by itself (no_controls_card.txt; Settings has it)"
                                           : "waits for 20 s of play with the hands free");
        seen = seen || stopped;
    }
    const bool up = ingamemenu::Shown();
    if (g_cardAsked.load(std::memory_order_relaxed) && up) {
        g_cardAsked.store(false, std::memory_order_relaxed);
    }
    static bool wasUp = false;
    if (wasUp && !up && !g_cardAsked.load(std::memory_order_relaxed)) {
        g_cardShowing.store(false, std::memory_order_relaxed);  // closed: Settings is Settings again
    }
    wasUp = up;
    if (seen || first.done()) {
        return;
    }
    if (!all) {
        in.busy = VrMenuBusy();
    }
    const bool gameplay = in.inPlay && !CutsceneDetected() && !in.busy.standoff && !in.busy.skip;
    const bool free = !g_vrMenu.open() && !up && !in.busy.sword && !in.busy.bow && !in.busy.gadget &&
                      !in.busy.reins && !all;
    if (first.Update(seen, gameplay, free, dt)) {
        g_cardShowing.store(true, std::memory_order_relaxed);
        g_cardAsked.store(true, std::memory_order_relaxed);
        ingamemenu::OpenPage(ingamemenu::kPageSettings, "the first-run controls card");
        Log("controls card: OPENED by itself after %.0f s of play (the in-game menu's Settings page; "
            "the controllers %s Sense)",
            first.played(), g_senseFixes.load(std::memory_order_relaxed) ? "are taken as" : "are not");
        SaveCardSeen("shown by itself once");
    }
}

// Once an input frame, with the player's own grips, triggers, B and right stick. Says what
// the game may not have (vrmenu::Output); the caller takes it off the pad.
vrmenu::Output UpdateVrMenu(const float grip[2], const float trigger[2], bool b, float stickX,
                            XrTime displayTime) {
    static bool layout = false;
    if (!layout) {
        g_vrMenu.SetLayout(vrmenupanel::MakeLayout());
        layout = true;
    }
    static LARGE_INTEGER last{};
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart == 0
                         ? 0.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    last = time;

    vrmenu::Input in;
    in.dt = dt;
    in.enabled = VrMenuEnabled();
    in.inPlay = ShowingGameplay();
    in.b = b;
    in.stickX = stickX;
    in.openAsk = g_guideAsk;  // a sign asked for the guide (hand_signs.txt "guide")
    g_guideAsk = false;
    if (g_vrMenu.open()) {  // the pointers: only while it is open
        in.ray[0] = PointerRay(0, displayTime);
        in.ray[1] = PointerRay(1, displayTime);
    }
    g_vrMenuRay[0] = in.ray[0];
    g_vrMenuRay[1] = in.ray[1];
    vrmenu::Hands& hands = in.hands;
    for (int side = 0; side < 2; ++side) {
        hands.grip[side] = grip[side];
        hands.trigger[side] = trigger[side];
        hands.valid[side] = g_handPoseValid[side].load(std::memory_order_relaxed);
        for (int i = 0; i < 3; ++i) {
            hands.at[side][i] = g_handRaw[side][i].load(std::memory_order_relaxed);
        }
    }
    hands.headValid = g_headPoseValid.load(std::memory_order_relaxed);
    for (int i = 0; i < 3; ++i) {
        hands.head[i] = g_headPosition[i].load(std::memory_order_relaxed);
    }
    for (int i = 0; i < 4; ++i) {
        hands.headQ[i] = g_headOrientation[i].load(std::memory_order_relaxed);
    }
    const bool all = vrmenu::AllPressed(hands);
    ReadGuideSeen();
    const bool waiting = !g_guideSeen && !g_firstOpen.done();
    if (all || waiting) {
        in.busy = VrMenuBusy();  // only read when it could matter
    }
    if (waiting) {
        // Play: Jin's eyes (no loading or menu camera), no cutscene, standoff or skip ring.
        const bool gameplay = in.enabled && in.inPlay && !CutsceneDetected() && !in.busy.standoff &&
                              !in.busy.skip;
        const bool free = !g_vrMenu.open() && !in.busy.sword && !in.busy.bow && !in.busy.gadget &&
                          !in.busy.reins && !all;
        const bool past = g_firstOpen.pastPrologue();
        in.openGuide = g_firstOpen.Update(g_guideSeen, gameplay, free, dt);
        if (!past && g_firstOpen.pastPrologue()) {
            Log("vr menu: %.0f min of play in all: past the prologue, the guide opens by itself "
                "once the hands are free", vrmenu::kPrologueS / 60.0f);
        }
        const float save = g_firstOpen.ToSave();
        if (save >= 0.0f) {
            SavePlayed(save);
        }
    }

    UpdateControlsCard(in, all, dt);

    // vr_ui.txt guide_distance (R8): where the next opening puts the guide.
    const float guideDistance = vrui::GuideDistance(vrui::Current(g_exeDir));
    if (guideDistance != g_vrMenu.distance()) {
        Log("vr menu: the controls guide opens %.2f m ahead (%.2f m wide, the same angle as at %.2f m)%s",
            guideDistance, vrmenu::Menu::kWidth * guideDistance / vrmenu::Menu::kDistance, vrmenu::Menu::kDistance,
            guideDistance == vrmenu::Menu::kDistance ? " (as before)" : " (vr_ui.txt guide_distance)");
        g_vrMenu.SetDistance(guideDistance);
    }

    const vrmenu::Output out = g_vrMenu.Update(in);
    if (out.event == vrmenu::Event::Opened) {
        g_firstOpen.Shown();  // once a start, by itself or by clap
    }
    if (out.event == vrmenu::Event::Closed && out.closedBy == vrmenu::CloseBy::DontShow) {
        SaveGuideSeen();
    }
    UpdatePrayerPose(out, hands.headQ, dt);

    // A clap nearly made: why not, once per squeeze (for the headset test).
    static bool squeezed = false;
    if (all && !squeezed && in.enabled && in.inPlay && out.why != vrmenu::Why::Clap &&
        !g_vrMenu.open()) {
        float gap[3];
        for (int i = 0; i < 3; ++i) gap[i] = hands.at[1][i] - hands.at[0][i];
        Log("vr menu: all four pressed, no clap: %s (hands %.0f cm apart)",
            vrmenu::WhyName(out.why), 100.0f * std::sqrt(vrmenu::Dot3(gap, gap)));
    }
    squeezed = all;

    switch (out.event) {
        case vrmenu::Event::Opened:
            g_vrMenuWanted = true;
            PulseHand(0, 0.5f, 40000000, haptics::Category::Menu);
            PulseHand(1, 0.5f, 40000000, haptics::Category::Menu);
            Log("vr menu: OPEN on tab %d (%s)%s", g_vrMenu.tab(),
                g_vrMenu.first() ? "by itself, the first opening" : "a sign's ask",
                vrmenupanel::Ready() ? "" : "; its panel is being made");
            break;
        case vrmenu::Event::Closed:
            if (out.clickHand < 0) {  // a click buzzes its own hand, below
                PulseHand(0, 0.35f, 30000000, haptics::Category::Menu);
                PulseHand(1, 0.35f, 30000000, haptics::Category::Menu);
            }
            Log("vr menu: closed (%s)",
                out.closedBy == vrmenu::CloseBy::Clap      ? "prayer clap"
                : out.closedBy == vrmenu::CloseBy::B       ? "B"
                : out.closedBy == vrmenu::CloseBy::Off     ? "no_vr_menu.txt"
                : out.closedBy == vrmenu::CloseBy::DontShow ? "Don't show again"
                : out.closedBy == vrmenu::CloseBy::Pointer ? (out.clickHand == 0
                                                                  ? "Close, pointed at with the left hand"
                                                                  : "Close, pointed at with the right hand")
                                                           : "the game left play");
            break;
        case vrmenu::Event::Tab:
            if (out.clickHand < 0) {
                PulseHand(1, 0.25f, 15000000, haptics::Category::Menu);
            }
            Log("vr menu: tab %d%s", g_vrMenu.tab(),
                out.clickHand == 0   ? " (pointed, left hand)"
                : out.clickHand == 1 ? " (pointed, right hand)"
                                     : "");
            break;
        default:
            break;
    }
    // Pointing: a firm tick on a click, a light one when a ray comes onto a tab or button.
    for (int hand = 0; hand < 2; ++hand) {
        if (out.clickHand == hand) {
            PulseHand(hand, 0.6f, 30000000, haptics::Category::Menu);
        } else if (out.hoverTick[hand]) {
            PulseHand(hand, 0.15f, 10000000, haptics::Category::Menu);
        }
    }
    static bool pointed[2] = {false, false};
    for (int hand = 0; hand < 2; ++hand) {  // once per opening, for the headset test
        const bool on = g_vrMenu.open() && g_vrMenu.aim(hand).onPanel;
        if (on && !pointed[hand]) {
            Log("vr menu: the %s hand points at the panel (%.2f m)", hand == 0 ? "left" : "right",
                g_vrMenu.aim(hand).distance);
        }
        pointed[hand] = on || (pointed[hand] && g_vrMenu.open());
    }
    return out;
}

// --- Hand signs (game/HandSigns.h) --------------------------------------------------------
//
// The seal stance: the prayer clap with empty hands, held 0.3 s; then each hand tipped about
// its own X axis makes signs, and a sign or a chain of them casts a spell. hand_signs.txt
// (the game folder) turns it on and holds the table; off without it. XR thread only: PollActions
// runs it after the VR menu and takes the grips and triggers off the pad while it forms, lasts,
// and until they are all let go after it (so the charged punch, the gadgets and the fists see
// nothing); the fists stay muted 0.3 s more (HandSignsMuteFists).
handsigns::Recognizer g_handSigns;
onehandseal::Recognizer g_oneHand;  // the one-hand and fist seals (UpdateOneHandSeal)
std::atomic<bool> g_signsMute{false};
std::atomic<uint64_t> g_signsMuteTick{0};

// Light ticks after an accept or a fizzle: each its own short pulse, 70 ms apart.
struct SignTick {
    uint64_t at = 0;
    int hand = 0;
    float amplitude = 0.0f;
    uint64_t ns = 0;
};
SignTick g_signTicks[8];

void QueueSignTick(uint64_t at, int hand, float amplitude, uint64_t ns) {
    for (SignTick& t : g_signTicks) {
        if (t.at == 0) {
            t = SignTick{at, hand, amplitude, ns};
            return;
        }
    }
}

void PlaySignTicks(uint64_t now) {
    for (SignTick& t : g_signTicks) {
        if (t.at != 0 && now >= t.at) {
            PulseHand(t.hand, t.amplitude, t.ns, haptics::Category::Interaction);
            t.at = 0;
        }
    }
}

// A refused spell (docs/JUTSU.md 2.1): three short weak pulses on both hands, 90 ms apart.
void RefuseBuzz(uint64_t now) {
    for (int side = 0; side < 2; ++side) {
        PulseHand(side, 0.2f, 15000000, haptics::Category::Interaction);
        QueueSignTick(now + 90, side, 0.2f, 15000000);
        QueueSignTick(now + 180, side, 0.2f, 15000000);
    }
}

// A spell's effect, by its id: the jutsu rules (game/Jutsu.h: cost, cooldown, refusals) decide
// and start it (JutsuGame.cpp, through the art's registered code: JutsuArts.h), and play its cast
// sound or the fizzle (JutsuSound.h); the guide is the VR menu's, opened here.
// `empowered`: cast with both hands (the clap, the fist seal; Jutsu.h PowerOf). `hand`: the hand
// that made the last sign (0 left, 1 right, 2 both), the sound's side.
// The player's own signs (game/JutsuSigns.h, docs/JUTSU-SIGNS.md): the plan the tables were made of
// (the arts that cast, their chains and levels), and the arts told once this session that their next
// level needs the next rank. XR thread only.
jutsu::signs::Plan g_signsPlan;
handsigns::Config g_signsFile;  // hand_signs.txt as read (its settings make the tables)
bool g_saidRank[jutsu::kSpells] = {};

// `level`: the signs made (JutsuSigns.h ParseLevelId; 0: a fixed spell, or the file's own table), `way`
// how ("the clap", ...), for the log.
void CastSpell(const std::string& id, uint64_t now, bool empowered, int hand, int level = 0, const char* way = "") {
    namespace sg = jutsu::signs;
    jutsu::Spell spell = jutsu::Spell::Count;
    int learned = 0, chain = 0;
    if (level > 0 && jutsu::SpellOfId(id, &spell)) {
        learned = sg::Learned(jutsu::TreeRank(spell).load(std::memory_order_relaxed));
        const sg::Way w = std::string(way) == "the clap" ? sg::Way::Clap : sg::Way::Seal;
        for (const sg::Row& r : g_signsPlan.rows[static_cast<int>(w)]) {
            if (r.spell == spell) chain = sg::CountOf(r.chain);
        }
        Log("jutsu signs: CAST %s level %d of %d learned (signs made %d) by %s; its chain has %d sign(s)", id.c_str(),
            level, learned, level, way, chain);
    }
    if (!jutsu::Ask(id, empowered, hand, level)) {
        RefuseBuzz(now);
        return;
    }
    if (id == "guide") {
        g_guideAsk = true;  // UpdateVrMenu opens it next frame
    }
    // Cast at the rank learned with a longer chain: the next level is the next rank's (said once a
    // session an art, when that rank is built).
    if (spell != jutsu::Spell::Count && level == learned && chain > learned && !g_saidRank[static_cast<int>(spell)]) {
        const skills::Node* n = skills::NodeOfSpell(spell);
        if (n && learned + 1 <= n->ranks && skills::Built(*n, learned + 1)) {
            g_saidRank[static_cast<int>(spell)] = true;
            const std::string next = sg::LevelName(learned + 1);
            Log("jutsu signs: %s cast at level %d, its rank: level %s needs rank %s (said once)", id.c_str(), level,
                next.c_str(), next.c_str());
            jutsu::Say(spell, ("level " + next + " needs rank " + next + ". Jutsu, in the VR menu").c_str());
        }
    }
}

// A chain made while recording (JutsuSigns.h RecordClapTable, RecordSealTable): kept or refused, said
// on a banner, and the Skills page opens again on the art's signs.
void RecordMade(jutsu::signs::Way way, const std::string& made, uint64_t now) {
    namespace sg = jutsu::signs;
    jutsu::Spell spell = jutsu::Spell::Count;
    sg::Way armed = sg::Way::Clap;
    if (!sg::ArmedNow(now, &spell, &armed) || armed != way) {
        Log("jutsu signs: a recording's chain (%s) came with no recording asked: dropped", made.c_str());
        return;
    }
    sg::Disarm();
    std::string say;
    const sg::Took took = jutsu::loadout::Recorded(spell, way, made, &say);
    if (took == sg::Took::Kept || took == sg::Took::Same) {
        jutsusound::Learned();
    } else {
        jutsusound::Fizzle();
        RefuseBuzz(now);
    }
    jutsu::Say(spell, say.c_str());
    skills::ShowSigns(spell);
}

// jutsu.txt (game/Jutsu.h): the spells' costs and cooldowns, read again when it changes.
void ReadJutsu() {
    skills::Tick(g_exeDir);          // the skill tree and its Skills page (SkillTree.h): its own pace
    jutsu::loadout::Tick(g_exeDir);  // the jutsu loadout (JutsuLoadout.h), after the tree: its slots
    static uint64_t last = 0;
    static bool first = true;
    static std::string seen;
    const uint64_t now = GetTickCount64();
    if (!first && now - last < 1000) {
        return;
    }
    last = now;
    bool exists = false;
    const std::string text = ReadSmallFile(g_exeDir + L"jutsu.txt", &exists);
    const std::string key = (exists ? "1" : "0") + text;
    if (!first && key == seen) {
        return;
    }
    first = false;
    seen = key;
    jutsu::SetSettings(exists, text);
}

// kanashibari.txt (game/Kanashibari.h): the secret jutsu's realm, read again when it changes.
void ReadKanashibari() {
    static uint64_t last = 0;
    static bool first = true;
    static std::string seen;
    const uint64_t now = GetTickCount64();
    if (!first && now - last < 1000) {
        return;
    }
    last = now;
    bool exists = false;
    const std::string text = ReadSmallFile(g_exeDir + L"kanashibari.txt", &exists);
    const std::string key = (exists ? "1" : "0") + text;
    if (!first && key == seen) {
        return;
    }
    first = false;
    seen = key;
    kanashibari::SetSettings(exists, text);
}

// The onryō's arts' own files (JutsuArts.h), each read again when it changes: one row an art.
void ReadArts() {
    struct File {
        const wchar_t* name;
        void (*set)(bool exists, const std::string& text);
        std::string seen;
    };
    static File files[] = {{L"urami.txt", urami::SetSettings, ""}, {L"sumigakure.txt", sumigakure::SetSettings, ""},
                           {L"gofu.txt", gofu::SetSettings, ""}, {L"hitodama.txt", hitodama::SetSettings, ""},
                           {L"onibi.txt", onibi::SetSettings, ""}, {L"tsukumo.txt", tsukumo::SetSettings, ""},
                           {L"ikazuchi.txt", ikazuchi::SetSettings, ""}};
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    if (last != 0 && now - last < 1000) {
        return;
    }
    last = now;
    for (File& f : files) {
        bool exists = false;
        const std::string text = ReadSmallFile(g_exeDir + f.name, &exists);
        std::string key = (exists ? "1" : "0") + text;
        if (key == f.seen) continue;
        f.seen = std::move(key);
        f.set(exists, text);
    }
}

// ki.txt (game/Ki.h): Ki, the mod's abilities' keys, read again when it changes.
void ReadKi() {
    static uint64_t last = 0;
    static bool first = true;
    static std::string seen;
    const uint64_t now = GetTickCount64();
    if (!first && now - last < 1000) {
        return;
    }
    last = now;
    bool exists = false;
    const std::string text = ReadSmallFile(g_exeDir + L"ki.txt", &exists);
    // The skill tree's Combat and Spirit skills (SkillTree.h: Hara, Zanshin, Inori): their words
    // after the player's, a word the player's file names left to it; read again when they change.
    const std::string tree = skills::KiWords(text);
    const std::string key = (exists ? "1" : "0") + text + "\x01" + tree;
    if (!first && key == seen) {
        return;
    }
    first = false;
    seen = key;
    ki::SetSettings(exists || !tree.empty(), tree.empty() ? text : text + "\n" + tree);
}

// The stance's feel (game/Jutsu.h Feel): a hum while it is held, a tick half way to a sign.
jutsu::Feel g_signFeel;

// The stance's poses (game/SignPose.h, hand_signs.txt `poses`): each palm held at its baseline
// tipped by its sign's step, snapped in 80 ms (the hands' poses below, PollActions), and the
// shapes the fingers take (CameraProbe.cpp PoseFingers reads them: SignPose).
signpose::Palms g_signPalms;
signpose::PalmsOut g_signPalmsOut;
std::atomic<bool> g_signPoseActive[2] = {false, false};
std::atomic<int> g_signPoseShape[2] = {0, 0};
std::atomic<uint64_t> g_signPoseTick{0};
// The clap's shapes this frame (UpdateSignPoses), published with the one-hand seal's
// (PublishSignPoses) so a hand never reads one frame of neither.
signpose::ClapPoses g_clapPoses;
signpose::ClapPoses::Out g_clapPoseOut;
signpose::SealPoses g_sealPoses;
signpose::FirstSeen g_posesSeen;  // the character poses' first time this session (the log)

// A character pose's first time this session: one line (SignPose.h, 2026-12-18).
void NoteFirstPose(signpose::Shape shape, int side, const char* by) {
    if (!signpose::IsCharacter(shape) || !g_posesSeen.Note(shape)) return;
    Log("hand signs: poses: a character pose, its first time this session: %s, the %s hand (%s)",
        signpose::ShapeName(shape), side == 0 ? "left" : "right", by);
}

void UpdateSignPoses(const handsigns::Output& out, const handsigns::Config& config, float dt) {
    const int bin[2] = {out.hand[0].bin, out.hand[1].bin};
    const bool stance = config.on && out.stance;
    const bool character = config.characterPoses;
    // While a tip (out, in) is wanted, each palm follows its controller: the tip is its own turn.
    const bool tipping = character && stance && out.tipWant != 0;
    const bool release[2] = {tipping, tipping};
    g_signPalmsOut = g_signPalms.Update(stance, config.poses, bin, config.step, dt, release);
    signpose::ClapView view;
    view.forming = config.on && g_handSigns.state() == handsigns::State::Building;
    view.stance = stance;
    view.chain = out.chain;
    for (int side = 0; side < 2; ++side) {
        view.state[side] = g_signPalmsOut.state[side];
        view.tip[side] = tipping ? handsigns::TipOf(out.tipFwd[side], out.tipSide[side], side) : 0;
    }
    g_clapPoseOut = g_clapPoses.Update(view, character, dt);
    g_clapPoseOut.active = g_clapPoseOut.active && config.poses;
    const signpose::Pair pair = g_clapPoseOut.pair;
    const bool fingers = g_clapPoseOut.active;
    static signpose::Pair said{signpose::Shape::Count, signpose::Shape::Count};  // none yet
    static bool was = false;
    if (fingers && (!was || said.left != pair.left || said.right != pair.right)) {
        Log("hand signs: poses: left palm %+.0f deg, %s; right palm %+.0f deg, %s",
            static_cast<float>(g_signPalmsOut.state[0]) * 90.0f, signpose::ShapeName(pair.left),
            static_cast<float>(g_signPalmsOut.state[1]) * 90.0f, signpose::ShapeName(pair.right));
        said = pair;
        NoteFirstPose(pair.left, 0, "the clap");
        NoteFirstPose(pair.right, 1, "the clap");
    } else if (!fingers && was) {
        Log("hand signs: poses: the hands go back to their own (%.0f ms)", signpose::kSnapS * 1000.0f);
    }
    was = fingers;
}

// The one-hand and fist seals' shapes (SignPose.h SealPoses), then both ways' published for the
// fingers (CameraProbe.cpp PoseFingers: SignPose). The clap's stance and a seal never run together
// (the seal ends on the clap's: Busy::clap); the clap's go first. After UpdateOneHandSeal.
void PublishSignPoses(const onehandseal::Output& seal) {
    const handsigns::Config& config = g_handSigns.config();
    signpose::SealView view;
    view.seal = config.on && config.poses && seal.seal;
    view.fist = seal.fist;
    view.side = seal.side;
    view.fwd = seal.fwd;
    view.sideDeg = seal.sideDeg;
    const signpose::SealPoses::Out one = g_sealPoses.Update(view, config.characterPoses);
    bool active[2] = {g_clapPoseOut.active, g_clapPoseOut.active};
    int shape[2] = {static_cast<int>(g_clapPoseOut.pair.left), static_cast<int>(g_clapPoseOut.pair.right)};
    static int said[2] = {-1, -1};
    for (int side = 0; side < 2 && !g_clapPoseOut.active; ++side) {
        active[side] = one.active[side];
        shape[side] = static_cast<int>(one.shape[side]);
        const int now = one.active[side] ? shape[side] : -1;
        if (now != said[side]) {
            said[side] = now;
            if (one.active[side]) {
                Log("one-hand seal: poses: the %s hand %s (%s, forward %+.0f side %+.0f deg)",
                    side == 0 ? "left" : "right", signpose::ShapeName(one.shape[side]),
                    seal.fist ? "the fist seal" : "the one-hand seal", seal.fwd, seal.sideDeg);
                NoteFirstPose(one.shape[side], side, seal.fist ? "the fist seal" : "the one-hand seal");
            } else {
                Log("one-hand seal: poses: the %s hand goes back to its own (%.0f ms)",
                    side == 0 ? "left" : "right", signpose::kSnapS * 1000.0f);
            }
        }
    }
    for (int side = 0; side < 2; ++side) {
        g_signPoseShape[side].store(shape[side], std::memory_order_relaxed);
        g_signPoseActive[side].store(active[side], std::memory_order_relaxed);
    }
    g_signPoseTick.store(GetTickCount64(), std::memory_order_relaxed);
}

// The player's own signs' tables (JutsuSigns.h): the arts that cast now (the equipped; with
// jutsu_loadout.txt off every art, the equipped first), a spell a level learned, hand_signs.txt's
// settings; while a recording is asked, that way's recording table. Both recognizers get them.
void ApplySigns(const char* why) {
    namespace sg = jutsu::signs;
    const handsigns::Config& file = g_signsFile;
    if (!file.on || file.fixedTable) return;
    const uint64_t now = GetTickCount64();
    jutsu::Spell recSpell = jutsu::Spell::Count;
    sg::Way recWay = sg::Way::Clap;
    const bool rec = sg::ArmedNow(now, &recSpell, &recWay);
    const jutsu::loadout::SignsSnap snap = jutsu::loadout::SignsNow();
    std::vector<jutsu::Spell> casting = snap.equipped;
    if (!snap.on) {
        for (int i = 0; i < jutsu::kSpells; ++i) {
            const jutsu::Spell s = static_cast<jutsu::Spell>(i);
            if (sg::Editable(s) && jutsu::Arts().Of(s) && std::find(casting.begin(), casting.end(), s) == casting.end()) {
                casting.push_back(s);
            }
        }
    }
    int learned[jutsu::kSpells];
    for (int i = 0; i < jutsu::kSpells; ++i) learned[i] = jutsu::TreeRank(static_cast<jutsu::Spell>(i)).load(std::memory_order_relaxed);
    g_signsPlan = sg::MakePlan(snap.book, casting, learned);
    std::string bad;
    const handsigns::Config clap = rec && recWay == sg::Way::Clap ? sg::RecordClapTable(file) : sg::ClapTable(file, g_signsPlan, &bad);
    const onehandseal::Table seal = rec && recWay == sg::Way::Seal ? sg::RecordSealTable() : sg::SealTable(g_signsPlan);
    g_handSigns.SetConfig(clap);
    g_oneHand.SetTable(seal);
    jutsu::loadout::SetHandSigns(clap);  // the VR menu's pages
    Log("jutsu signs: the tables (%s; %s): clap: %s; seal: %s; left out (a first sign taken): %s%s%s", why,
        snap.on ? "the equipped arts" : "jutsu_loadout.txt off: every art, the equipped first",
        sg::Describe(g_signsPlan, sg::Way::Clap).c_str(), sg::Describe(g_signsPlan, sg::Way::Seal).c_str(),
        sg::DescribeLeft(g_signsPlan).c_str(), bad.empty() ? "" : "; chains not read in its step: ", bad.c_str());
    if (rec) {
        Log("jutsu signs: RECORDING %s's %s chain (%d chains of up to %d signs in the table; %.0f s left): make the %s and "
            "up to %d signs; it ends at the third, %.1f s after the last, or on letting go",
            jutsu::SpellId(recSpell), sg::WayId(recWay),
            recWay == sg::Way::Clap ? static_cast<int>(clap.spells.size()) : seal.count, sg::kMostLevels,
            static_cast<double>(sg::Armed().until.load(std::memory_order_relaxed) > now
                                    ? sg::Armed().until.load(std::memory_order_relaxed) - now
                                    : 0) /
                1000.0,
            recWay == sg::Way::Clap ? "seal stance (the clap)" : "one-hand seal", sg::kMostLevels, g_signsFile.alone);
    }
}

// The tables made again when what they are made of changed (the book, the loadout, the ranks: looked at
// once a second; a recording asked or ended: every frame), once both recognizers are idle.
void RebuildSigns(uint64_t now) {
    namespace sg = jutsu::signs;
    static uint64_t last = 0;
    static std::string seen;
    static bool pending = false;
    static bool wasRecording = false;
    static int armedWas = -1;
    if (!g_signsFile.on || g_signsFile.fixedTable) return;
    {
        jutsu::Spell s = jutsu::Spell::Count;
        sg::Way w = sg::Way::Clap;
        const int armed = sg::ArmedNow(now, &s, &w) ? static_cast<int>(s) * sg::kWays + static_cast<int>(w) : -1;
        if (armed != armedWas) {
            armedWas = armed;
            last = 0;  // the key now
        }
    }
    if (last == 0 || now - last >= 1000) {
        last = now;
        const jutsu::loadout::SignsSnap snap = jutsu::loadout::SignsNow();
        std::string key = sg::BookLines(snap.book) + (snap.on ? "on" : "off");
        for (jutsu::Spell s : snap.equipped) key += std::string(" ") + jutsu::SpellId(s);
        for (int i = 0; i < jutsu::kSpells; ++i) {
            key += static_cast<char>('0' + jutsu::TreeRank(static_cast<jutsu::Spell>(i)).load(std::memory_order_relaxed));
        }
        key += std::to_string(jutsu::CastableMask(jutsu::Arts()));
        jutsu::Spell s = jutsu::Spell::Count;
        sg::Way w = sg::Way::Clap;
        const bool rec = sg::ArmedNow(now, &s, &w);
        if (rec) key += std::string(" rec ") + jutsu::SpellId(s) + sg::WayId(w);
        if (wasRecording && !rec) Log("jutsu signs: the recording ended (made, or its %.0f s are up)", sg::kRecordMs / 1000.0);
        wasRecording = rec;
        if (key != seen) {
            seen = key;
            pending = true;
        }
    }
    if (pending && g_handSigns.state() == handsigns::State::Idle && g_oneHand.state() == onehandseal::State::Idle) {
        pending = false;
        ApplySigns("the loadout, the book, the ranks or a recording changed");
    }
}

void ReadHandSigns() {
    static uint64_t last = 0;
    static bool first = true;
    static std::string seen;
    const uint64_t now = GetTickCount64();
    if (!first && now - last < 1000) {
        return;
    }
    last = now;
    bool exists = false;
    const std::string text = ReadSmallFile(g_exeDir + L"hand_signs.txt", &exists);
    const std::string key = (exists ? "1" : "0") + text;
    if (!first && key == seen) {
        return;
    }
    first = false;
    seen = key;
    bool migrated = false;
    // The shipped table with each spell's signs as they are now: an old spell keeps its own until the
    // art that takes its place is registered (JutsuArts.h ActiveSigns); a player's own table as it is.
    const handsigns::Config file = handsigns::Parse(exists, handsigns::Migrated(text, &migrated));
    const bool was = g_handSigns.config().on;
    g_signsFile = file;
    if (migrated) {
        Log("hand signs: hand_signs.txt has a spell table the mod shipped before: read with today's "
            "spells (HandSigns.h kBetaTable), its other settings kept");
    }
    if (!file.fixedTable && file.on) {
        // The player's own signs (JutsuSigns.h): the tables from the book of the save in play; the file
        // gives the settings, and a player's own spell lines seed the book once.
        jutsu::loadout::SetSignFile(file, jutsu::IsShippedTable(file));
        ApplySigns("hand_signs.txt read");
    } else {
        // `table` (the file's own spell table, as before the player's own signs), or no file / off.
        const handsigns::Config fixed = jutsu::ActiveTable(file, jutsu::Arts());
        g_handSigns.SetConfig(fixed);
        g_oneHand.SetTable(jutsu::ActiveTips(jutsu::Arts()));
        jutsu::loadout::SetHandSigns(fixed);  // the VR menu's Skills page shows the signs
        if (file.fixedTable && file.on) {
            Log("hand signs: `table` in hand_signs.txt: its own spell table casts, as before the player's own signs "
                "(no levels; docs/JUTSU-SIGNS.md)");
        }
    }
    const handsigns::Config& config = g_handSigns.config();
    jutsusound::Configure(config.on && config.sounds, config.volume);  // the jutsu's synthesized sounds
    if (!config.on) {
        if (was) g_handSigns.Reset();
        Log("hand signs: OFF (%s)", exists ? "\"off\" in hand_signs.txt" : "no hand_signs.txt");
        return;
    }
    std::string spells;
    for (const handsigns::Spell& spell : config.spells) {
        spells += spells.empty() ? "" : ", ";
        spells += spell.id;
        if (spell.effect != spell.id) spells += " (as " + spell.effect + ")";
        spells += " =";
        for (const handsigns::Sign& sign : spell.signs) {
            spells += " " + handsigns::SignText(sign, config.step);
        }
    }
    Log("hand signs: ON (seal stance: the prayer clap with empty hands, held 0.3 s; hold %.2f s, "
        "tolerance %.1f deg, steps of %.0f deg, timeout %.1f s, purity %.0f deg, idle %.0f s, "
        "%s%s%s); %s table: %s",
        config.hold, config.tolerance, config.step, config.timeout, config.purity, config.idle,
        config.autocast ? "auto-cast" : "cast on the triggers' release only",
        config.probe ? ", PROBE: angles logged in the stance" : "",
        config.axes ? ", AXES: each hand's x, y and z angles (some spell names y or z)" : "",
        config.builtIn ? "the built-in" : "the file's", spells.c_str());
    {
        // No chain may be another's or the start of another's (the shorter would cast first).
        std::string pair;
        const int clash = handsigns::Collisions(config, &pair);
        if (clash > 0) {
            Log("hand signs: %d spell chain(s) also start a longer one, the first: %s (the shorter casts when no "
                "other sign follows in %.1f s, or the hands let go or part)",
                clash, pair.c_str(), config.alone);
        } else {
            Log("hand signs: no spell chain collides with another (%d spells; out and in are both hands "
                "tipped %.0f deg out from the middle or into it, the one-hand seal's tips)",
                static_cast<int>(config.spells.size()), 90.0f);
        }
        // The one-hand seal's table (OneHandSeal.h kTable, code): the same rule.
        std::string onePair, tips;
        const onehandseal::Table& table = g_oneHand.table();
        for (int i = 0; i < table.count; ++i) {
            const onehandseal::Entry& e = table.rows[i];
            tips += (i ? ", " : "") + std::string(e.effect) + " = " +
                    onehandseal::ChainText(std::vector<onehandseal::Tip>(e.tips, e.tips + e.count));
        }
        const int oneClash = onehandseal::Collisions(table, &onePair);
        Log("one-hand seal: %d chains, %d also start a longer one%s%s: %s", table.count, oneClash,
            oneClash ? ", the first: " : "", onePair.c_str(), tips.c_str());
        // The four old spells, until the arts that take their places are registered.
        const jutsu::SignsNow now2 = jutsu::ActiveSigns(jutsu::Arts());
        if (file.fixedTable && (!now2.old.empty() || !now2.left.empty())) {
            Log("hand signs: the arts whose own signs wait: %s; with no sign until then: %s%s",
                now2.old.empty() ? "none" : now2.old.c_str(), now2.left.empty() ? "none" : now2.left.c_str(),
                jutsu::IsShippedTable(file) ? "" : " (the clap's table is the player's own: kept as it is)");
        }
        // The onryō's arts (docs/JUTSU-TREE.md 5.2): a table with the replaced Legends copies' ids
        // still casts (each read as the art that took its place); the arts it gives no sign.
        const jutsu::TableCheck check = file.fixedTable ? jutsu::CheckTable(file) : jutsu::TableCheck{};
        if (!check.old.empty()) {
            Log("hand signs: old ids read as the arts that replaced them: %s", check.old.c_str());
        }
        if (!check.unknown.empty()) {
            Log("hand signs: effects no art has (their signs do nothing): %s", check.unknown.c_str());
        }
        if (check.missingCount > 0) {
            Log("hand signs: %d art(s) have no sign in this table: %s (the shipped table has them all: "
                "HandSigns.h kBetaTable)",
                check.missingCount, check.missing.c_str());
        }
    }
    if (config.settle > 0.0f) {
        Log("hand signs: settle %.2f s: after a school's sign the hands rest at the clasp before the art's "
            "sign, or the art's sign is held that much longer (the tips are not held back)",
            config.settle);
    }
    if (config.menuTap > 0.0f) {
        Log("hand signs: menutap %.1f: the clap let go within it with no sign opens the VR menu",
            config.menuTap);
    }
    if (config.badLines > 0) {
        Log("hand signs: %d line(s) of hand_signs.txt not understood, the first: \"%s\"",
            config.badLines, config.firstBad.c_str());
    }
}

// What the stance's busy checks see now.
handsigns::Busy HandSignsBusy(bool any) {
    handsigns::Busy busy;
    const uint64_t now = GetTickCount64();
    if (any || g_handSigns.state() != handsigns::State::Idle) {
        busy.hands = VrMenuBusy();
    }
    {
        std::lock_guard lock(g_swordMutex);
        if (g_swordTick != 0 && now - g_swordTick <= 200) {
            busy.weapon = BladeInHand(g_sword);  // the katana out, or the tanto
        }
    }
    busy.weapon = busy.weapon || camera::WeaponInHand();
    const uint64_t rideTick = g_rideTick.load(std::memory_order_acquire);
    busy.riding = rideTick != 0 && now - rideTick <= 200;
    busy.down = realhit::JinIsDead() || realhit::JinIsDowned();
    busy.cutscene = CutsceneDetected() || clockslot::CutsceneNow(now);
    busy.menu = g_vrMenu.open() || clockslot::MenuNow(now);
    // The gesture guard (GestureGuard.h): the horse call's whistle has the hands. Only before the
    // clap forms: a stance that began first is never ended by it (the whistle waits for it).
    if (g_handSigns.state() == handsigns::State::Idle) {
        const gestureguard::Owner by = GuardOwner(gestureguard::Gesture::Signs, -1, now);
        busy.guard = by != gestureguard::Owner::Count;
        if (busy.guard && any) {
            GuardReport(gestureguard::Gesture::Signs, by, -1, now, "the jutsu clap does not form");
        }
    }
    return busy;
}

// Once an input frame, after the VR menu, with the player's own grips and triggers.
handsigns::Output UpdateHandSigns(const float grip[2], const float trigger[2]) {
    ReadHandSigns();
    ReadJutsu();
    ReadKanashibari();
    ReadArts();
    ReadKi();
    ki::Tick(jutsu::Base(), GetTickCount64());  // Ki's gains, regen, floor and readout (KiGame.h)
    RebuildSigns(GetTickCount64());  // the player's own signs' tables (JutsuSigns.h)
    static LARGE_INTEGER last{};
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart == 0
                         ? 0.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    last = time;
    const uint64_t now = GetTickCount64();
    PlaySignTicks(now);
    // The jutsu's sounds (JutsuSound.h): the realm's drone, and quiet while the game is paused.
    const bool jutsuPaused =
        !ShowingGameplay() || clockslot::MenuNow(now) || CutsceneDetected() || clockslot::CutsceneNow(now);
    jutsusound::Tick(now, kanashibari::RealmWeight(now), jutsuPaused);
    // Ikazuchi (IkazuchiGame.h): the aim, its line, the release and the strike's sounds and feel.
    ikazuchi::XrTick(now, jutsuPaused);
    const handsigns::Config& config = g_handSigns.config();
    if (!config.on) {
        g_signsMute.store(false, std::memory_order_relaxed);
        UpdateSignPoses(handsigns::Output(), config, dt);
        return handsigns::Output();
    }

    handsigns::Input in;
    in.dt = dt;
    in.inPlay = ShowingGameplay();
    vrmenu::Hands& hands = in.hands;
    for (int side = 0; side < 2; ++side) {
        hands.grip[side] = grip[side];
        hands.trigger[side] = trigger[side];
        const bool valid = g_handPoseValid[side].load(std::memory_order_relaxed);
        hands.valid[side] = valid;
        in.turnValid[side] = valid;
        for (int i = 0; i < 3; ++i) {
            hands.at[side][i] = g_handRaw[side][i].load(std::memory_order_relaxed);
        }
        for (int i = 0; i < 4; ++i) {
            in.turn[side][i] = g_handRawQ[side][i].load(std::memory_order_relaxed);
        }
    }
    hands.headValid = g_headPoseValid.load(std::memory_order_relaxed);
    for (int i = 0; i < 3; ++i) {
        hands.head[i] = g_headPosition[i].load(std::memory_order_relaxed);
    }
    for (int i = 0; i < 4; ++i) {
        hands.headQ[i] = g_headOrientation[i].load(std::memory_order_relaxed);
    }
    const bool any = vrmenu::AnyPressed(hands);
    in.busy = HandSignsBusy(any);
    // Knuckle to knuckle is the fist seal's (OneHandSeal.h), never the clap.
    in.fistShape = onehandseal::Knuckles(hands, in.turn) || g_oneHand.fist();

    // The jutsu clap's sound when the palms actually meet (the owner, 2026-12-16 ~14:50: "the jutsu
    // clap should play when you put your hands together in seal stance"): the hands closing fast
    // (over 0.6 m/s) across 10 cm apart, empty-handed and in play, once per meeting (they must part
    // past 16 cm before the next). The grips-and-triggers moment below no longer plays it if this did.
    static float lastGap = -1.0f;
    static bool apart = true;
    static uint64_t lastClapTick = 0;
    if (hands.valid[0] && hands.valid[1] && in.inPlay && !in.fistShape) {
        float d2 = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const float d = hands.at[0][i] - hands.at[1][i];
            d2 += d * d;
        }
        const float gap = std::sqrt(d2);
        if (gap > 0.16f) apart = true;
        const float closing = lastGap >= 0.0f && dt > 0.0f ? (lastGap - gap) / dt : 0.0f;
        // 2026-12-18 ("sometimes it can trigger too many times"): only as the stance forms (no sign
        // under way), and at most once in 0.7 s.
        const bool signing = g_handSigns.state() != handsigns::State::Idle;
        if (apart && gap < 0.10f && lastGap >= 0.10f && closing > 0.6f && !signing && now - lastClapTick > 700 &&
            !in.busy.weapon && !in.busy.menu && !in.busy.down && !in.busy.cutscene) {
            apart = false;
            lastClapTick = now;
            jutsusound::Clap();
            Log("hand signs: the palms met (%.0f cm apart, closing %.1f m/s): the clap's sound", gap * 100.0f, closing);
        }
        lastGap = gap;
    } else {
        lastGap = -1.0f;
    }

    const handsigns::State before = g_handSigns.state();
    const handsigns::Output out = g_handSigns.Update(in);
    g_signsMute.store(out.muteFists, std::memory_order_relaxed);
    if (out.muteFists) {
        g_signsMuteTick.store(now, std::memory_order_relaxed);
    }

    // Forming: said once per squeeze, for the headset test.
    if (before == handsigns::State::Idle && g_handSigns.state() == handsigns::State::Building) {
        Log("hand signs: the clap forms at the chest: the grips and triggers kept from the game");
        if (now - lastClapTick > 800) jutsusound::Clap();  // not heard as the palms met: heard now
    }
    if (out.entered) {
        PulseHand(0, 0.5f, 40000000, haptics::Category::Interaction);
        PulseHand(1, 0.5f, 40000000, haptics::Category::Interaction);
        Log("hand signs: SEAL STANCE (baselines taken; left q=(%.3f,%.3f,%.3f,%.3f), right "
            "q=(%.3f,%.3f,%.3f,%.3f)); now tip a hand %.0f deg (fingers forward or back) and hold "
            "%.2f s: a hum while held, a tick half way",
            in.turn[0][0], in.turn[0][1], in.turn[0][2], in.turn[0][3], in.turn[1][0],
            in.turn[1][1], in.turn[1][2], in.turn[1][3], config.step, config.hold);
    }
    // The feel (docs/JUTSU.md 2.1): a soft hum on both hands every 0.5 s in the stance, and a
    // faint tick on a hand as it passes half a step (half way to a sign).
    {
        jutsu::FeelIn feel;
        feel.stance = out.stance;
        feel.dt = dt;
        feel.step = config.step;
        for (int side = 0; side < 2; ++side) {
            const handsigns::HandState& h = out.hand[side];
            float t = std::fabs(h.angle);
            if (config.axes) t = std::fmax(t, std::fmax(std::fabs(h.angleY), std::fabs(h.angleZ)));
            feel.turn[side] = t;
        }
        const jutsu::FeelOut felt = g_signFeel.Update(feel);
        if (felt.hum) {
            PulseHand(0, 0.12f, 15000000, haptics::Category::Interaction);
            PulseHand(1, 0.12f, 15000000, haptics::Category::Interaction);
        }
        for (int side = 0; side < 2; ++side) {
            if (!felt.half[side]) continue;
            PulseHand(side, 0.18f, 8000000, haptics::Category::Interaction);
            Log("hand signs: the %s hand is half way to a sign (%.0f of %.0f deg)",
                side == 0 ? "left" : "right", feel.turn[side], config.step);
        }
    }
    if (out.fizzled != handsigns::Fizzle::None) {
        PulseHand(0, 0.15f, 10000000, haptics::Category::Interaction);
        PulseHand(1, 0.15f, 10000000, haptics::Category::Interaction);
        QueueSignTick(now + 70, 0, 0.15f, 10000000);
        QueueSignTick(now + 70, 1, 0.15f, 10000000);
        jutsusound::Fizzle();
        Log("hand signs: fizzle (%s)", handsigns::FizzleName(out.fizzled));
    }
    if (out.accepted > 0) {
        const int hand = out.acceptHand;
        if (out.cast < 0) jutsusound::Sign(out.accepted, hand);  // a cast has its own release
        for (int side = 0; side < 2; ++side) {
            if (hand != 2 && hand != side) continue;
            PulseHand(side, 0.35f, 25000000, haptics::Category::Interaction);
            for (int k = 1; k < out.accepted && k < handsigns::kMaxSigns; ++k) {
                QueueSignTick(now + 70 * static_cast<uint64_t>(k), side, 0.2f, 10000000);
            }
        }
        Log("hand signs: sign %d %s%s (%s moved; left %.0f deg, right %.0f deg)", out.accepted,
            handsigns::SignText(out.sign, config.step).c_str(),
            out.joined     ? ", replacing the one-hand sign the other hand joined (the same-way pair)"
            : out.replaced ? ", replacing the one passed"
                           : "",
            hand == 2 ? "both hands" : hand == 0 ? "the left hand" : "the right hand",
            out.hand[0].angle, out.hand[1].angle);
        if (out.pair) {
            Log("hand signs: the opposite pair, by the whole fingertip tips: left %+.0f, right %+.0f deg "
                "(swing %.0f, %.0f; each %.0f+, %.0f+ apart)",
                out.hand[0].whole, out.hand[1].whole, out.hand[0].swing, out.hand[1].swing,
                handsigns::kPairEachDeg, handsigns::kPairTotalDeg);
        }
        // The chain's way (dev): which spell it is the start of, and the next sign wanted.
        const int toward = handsigns::Toward(config, g_handSigns.chain());
        if (toward >= 0 && out.cast < 0) {
            const handsigns::Spell& spell = config.spells[toward];
            const size_t made = g_handSigns.chain().size();
            Log("hand signs: chain %d of %s's %d; next: %s", static_cast<int>(made), spell.id.c_str(),
                static_cast<int>(spell.signs.size()),
                made < spell.signs.size() ? handsigns::SignText(spell.signs[made], config.step).c_str()
                                          : "the triggers let go");
        } else if (toward < 0 && out.cast < 0) {
            Log("hand signs: chain %d starts no spell (it fizzles when the triggers let go)", out.accepted);
        }
    }
    if (out.passedOver) {
        Log("hand signs: %s passed over (the chain %d is the start of a longer spell; a hand on its way)",
            handsigns::SignText(out.passed, config.step).c_str(), out.chain);
    }
    // The clasp between the school and the art (`settle`, docs/JUTSU-TREE.md 2.1).
    if (out.settleWait) {
        Log("hand signs: settle: no clasp seen since the school's sign: this one must be held %.2f s, not %.2f",
            config.hold + config.settle, config.hold);
    }
    if (out.settled) {
        Log("hand signs: settle: the clasp held %.2f s: the art's sign may come", config.settle);
    }
    // The same-way pair (kSameHoldS): said at most once a second.
    if (out.sameWait) {
        static uint64_t lastSame = 0;
        if (now - lastSame >= 1000) {
            lastSame = now;
            Log("hand signs: both hands tip the same way toward a pair (%.0f+ deg each, left %+.0f, right %+.0f): "
                "a one-hand sign waits up to %.2f s",
                handsigns::kSameEachDeg, out.hand[0].whole, out.hand[1].whole, handsigns::kSameHoldS);
        }
    }
    // Out and in (dev, `probe`): each hand's measure and match while a tip is wanted, 10 times a
    // second.
    if (config.probe && out.tipWant != 0) {
        static uint64_t lastTip = 0;
        if (now - lastTip >= 100) {
            lastTip = now;
            Log("hand signs tip: want %s; left side %+.0f fwd %+.0f match %.2f, right side %+.0f fwd %+.0f "
                "match %.2f; both held %.2f of %.2f s",
                out.tipWant > 0 ? "out" : "in", out.tipSide[0], out.tipFwd[0], out.tipScore[0], out.tipSide[1],
                out.tipFwd[1], out.tipScore[1], out.tipHeld, config.hold);
        }
    }
    if (out.cast >= 0 && out.cast < static_cast<int>(config.spells.size())) {
        const handsigns::Spell& spell = config.spells[out.cast];
        PulseHand(0, 0.9f, 120000000, haptics::Category::Interaction);
        PulseHand(1, 0.9f, 120000000, haptics::Category::Interaction);
        std::string signs;
        for (const handsigns::Sign& sign : spell.signs) {
            signs += (signs.empty() ? "" : " ") + handsigns::SignText(sign, config.step);
        }
        Log("hand signs: CAST %s (%s)%s%s%s", spell.id.c_str(), signs.c_str(),
            spell.effect != spell.id ? " as " : "",
            spell.effect != spell.id ? spell.effect.c_str() : "",
            out.alone ? ", no other sign followed" : "");
        if (spell.effect == jutsu::signs::kRecordEffect) {
            RecordMade(jutsu::signs::Way::Clap, signs, now);  // a recording (JutsuSigns.h), no cast
        } else {
            std::string effect;
            int level = 0;
            jutsu::signs::ParseLevelId(spell.id, &effect, &level);
            CastSpell(spell.effect, now, true, 2, level, "the clap");  // both hands, empowered; the art's sound
        }
    }
    {
        // The let-go grace (kLetGoGraceS): said once each time it starts.
        static bool inGrace = false;
        if (out.graceGrip && !inGrace) {
            Log("hand signs: grips or triggers let go: the stance waits %.1f s (one grip alone never ends it)",
                handsigns::kLetGoGraceS);
        }
        inGrace = out.graceGrip;
    }
    if (out.cancelled != handsigns::Cancel::None) {
        Log("hand signs: the stance ends: %s%s%s", handsigns::CancelName(out.cancelled),
            out.cancelled == handsigns::Cancel::Busy ? ", " : "", out.busyWhy);
    }
    if (out.noSign) {
        // How far from a sign the hands were (docs/JUTSU.md): a sign needs a turn within the
        // tolerance of a step.
        Log("hand signs: no sign was made in %.1f s; the biggest turns: left x %.0f y %.0f z %.0f, "
            "right x %.0f y %.0f z %.0f deg%s (a sign: a hand turned %.0f deg, +-%.0f, and held "
            "%.2f s)",
            out.stanceS, out.peak[0][0], out.peak[0][1], out.peak[0][2], out.peak[1][0],
            out.peak[1][1], out.peak[1][2], config.axes ? "" : " (y: off the x axis)", config.step,
            config.tolerance, config.hold);
    }
    if (out.menuTap) {
        g_guideAsk = true;  // UpdateVrMenu opens it next frame
        Log("hand signs: the clap let go after %.1f s with no sign (menutap %.1f): the VR menu "
            "opens", out.stanceS, config.menuTap);
    }

    // P1: both hands' angles 10 times a second in the stance, the raw turns once a second.
    if (config.probe && out.stance) {
        static uint64_t lastAngles = 0, lastTurns = 0;
        if (now - lastAngles >= 100) {
            lastAngles = now;
            Log("hand signs probe: left %+.1f deg (swing %.1f, bin %d%s), right %+.1f deg (swing "
                "%.1f, bin %d%s), right minus left %+.1f, chain %d, triggers %.2f %.2f",
                out.hand[0].angle, out.hand[0].swing, out.hand[0].bin,
                out.hand[0].clear ? "" : ", UNCLEAR", out.hand[1].angle, out.hand[1].swing,
                out.hand[1].bin, out.hand[1].clear ? "" : ", UNCLEAR", out.relative, out.chain,
                trigger[0], trigger[1]);
        }
        if (config.axes && now - lastAngles < 5) {  // the y and z angles, with the line above
            Log("hand signs probe: left y %+.1f z %+.1f (bins %d %d), right y %+.1f z %+.1f (bins "
                "%d %d)",
                out.hand[0].angleY, out.hand[0].angleZ, out.hand[0].binY, out.hand[0].binZ,
                out.hand[1].angleY, out.hand[1].angleZ, out.hand[1].binY, out.hand[1].binZ);
        }
        if (now - lastTurns >= 1000) {
            lastTurns = now;
            Log("hand signs probe: raw left q=(%.3f,%.3f,%.3f,%.3f) right q=(%.3f,%.3f,%.3f,%.3f)",
                in.turn[0][0], in.turn[0][1], in.turn[0][2], in.turn[0][3], in.turn[1][0],
                in.turn[1][1], in.turn[1][2], in.turn[1][3]);
        }
    }
    UpdateSignPoses(out, config, dt);
    return out;
}

// --- The one-hand seal (game/OneHandSeal.h) --------------------------------------------------
//
// Any free hand a fist with the thumb on the rest, held still on the chest's centre line 0.3 s
// (no thumb-rest sensor: 0.5 s), then that hand tipped: the
// same spells as the clap's, with a weapon in the other hand or between punches. On while
// hand_signs.txt is; its hold, timeout and idle. XR thread only.
jutsu::Feel g_oneHandFeel;

onehandseal::Output UpdateOneHandSeal(const float grip[2], const float trigger[2], bool clapBusy) {
    static LARGE_INTEGER last{};
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart == 0
                         ? 0.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    last = time;
    const uint64_t now = GetTickCount64();
    const handsigns::Config& config = g_handSigns.config();
    if (!config.on) {
        if (g_oneHand.state() != onehandseal::State::Idle) g_oneHand.Reset();
        return onehandseal::Output();
    }
    onehandseal::Input in;
    in.dt = dt;
    in.on = true;
    in.inPlay = ShowingGameplay();
    in.hold = config.hold;
    in.timeout = config.timeout;
    in.alone = config.alone;
    in.idle = config.idle;
    vrmenu::Hands& hands = in.hands;
    for (int side = 0; side < 2; ++side) {
        hands.grip[side] = grip[side];
        hands.trigger[side] = trigger[side];
        const bool valid = g_handPoseValid[side].load(std::memory_order_relaxed);
        hands.valid[side] = valid;
        in.turnValid[side] = valid;
        for (int i = 0; i < 3; ++i) hands.at[side][i] = g_handRaw[side][i].load(std::memory_order_relaxed);
        for (int i = 0; i < 4; ++i) in.turn[side][i] = g_handRawQ[side][i].load(std::memory_order_relaxed);
    }
    hands.headValid = g_headPoseValid.load(std::memory_order_relaxed);
    for (int i = 0; i < 3; ++i) hands.head[i] = g_headPosition[i].load(std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i) hands.headQ[i] = g_headOrientation[i].load(std::memory_order_relaxed);
    // Only asked while a grip is down (the hands' state reads are cheap, the busy ones less so).
    const bool any = grip[0] >= vrmenu::kRelease || grip[1] >= vrmenu::kRelease;
    if (!any && g_oneHand.state() == onehandseal::State::Idle) return onehandseal::Output();
    for (int side = 0; side < 2; ++side) {
        in.free[side] = camera::HandFree(side);
        // The thumb down (the third of the seal's three: grip, trigger, thumb): on the thumb
        // rest, or on the stick where there is none (ThumbSense.h; then held kHoldNoRestS).
        in.rest[side] = ThumbDown(side);
        in.stickThumb[side] = ThumbOnStick(side);
    }
    {
        const vrmenu::Busy menuBusy = VrMenuBusy();
        in.busy.bow = menuBusy.bow;
        in.busy.standoff = menuBusy.standoff;
        const uint64_t rideTick = g_rideTick.load(std::memory_order_acquire);
        in.busy.riding = (rideTick != 0 && now - rideTick <= 200) || menuBusy.reins;
        in.busy.down = realhit::JinIsDead() || realhit::JinIsDowned();
        in.busy.cutscene = CutsceneDetected() || clockslot::CutsceneNow(now);
        in.busy.menu = g_vrMenu.open() || clockslot::MenuNow(now);
        in.busy.clap = clapBusy;
        // The gesture guard (GestureGuard.h): the horse call's whistle has the hands; only before
        // a seal forms (one that began first is never ended by it).
        if (g_oneHand.state() == onehandseal::State::Idle) {
            const gestureguard::Owner by = GuardOwner(gestureguard::Gesture::Signs, -1, now);
            in.busy.guard = by != gestureguard::Owner::Count;
            if (in.busy.guard) {
                GuardReport(gestureguard::Gesture::Signs, by, -1, now, "a seal does not form");
            }
        }
    }
    const onehandseal::State before = g_oneHand.state();
    const onehandseal::Output out = g_oneHand.Update(in);
    if (before == onehandseal::State::Idle && g_oneHand.state() == onehandseal::State::Forming) {
        if (out.fist) {
            Log("fist seal: both fists knuckle to knuckle at the chest: their grips and triggers kept "
                "from the game");
        } else {
            Log("one-hand seal: the %s hand is a fist at the chest (%s): its grip and trigger kept from "
                "the game",
                out.side == 0 ? "left" : "right",
                in.rest[out.side] < 0      ? "no thumb sensor: the grip and trigger held 0.5 s"
                : in.stickThumb[out.side] ? "grip, trigger and the thumb on the stick (no thumb rest): held 0.5 s"
                                          : "grip, trigger and thumb rest");
        }
    }
    if (out.entered && out.fist) {
        PulseHand(0, 0.5f, 40000000, haptics::Category::Interaction);
        PulseHand(1, 0.5f, 40000000, haptics::Category::Interaction);
        Log("fist seal: SEAL (both fists, an EMPOWERED cast); now tip the fists 90 deg forward, back, "
            "left (in) or right (out) and hold %.2f s", in.hold);
    } else if (out.entered) {
        PulseHand(out.side, 0.5f, 40000000, haptics::Category::Interaction);
        Log("one-hand seal: SEAL with the %s hand (the other hand %s); now tip it 90 deg forward, "
            "back, in or out and hold %.2f s",
            out.side == 0 ? "left" : "right",
            camera::HandFree(1 - out.side) ? "free" : "holds something", in.hold);
    }
    {
        jutsu::FeelIn feel;
        feel.stance = out.seal;
        feel.dt = dt;
        feel.step = 90.0f;
        if (out.side >= 0) feel.turn[out.side] = std::fmax(std::fabs(out.fwd), std::fabs(out.sideDeg));
        const jutsu::FeelOut felt = g_oneHandFeel.Update(feel);
        if (felt.hum && out.side >= 0) PulseHand(out.side, 0.12f, 15000000, haptics::Category::Interaction);
        if (out.side >= 0 && felt.half[out.side]) {
            PulseHand(out.side, 0.18f, 8000000, haptics::Category::Interaction);
        }
    }
    if (out.accepted != onehandseal::Tip::None) {
        PulseHand(out.side, 0.35f, 25000000, haptics::Category::Interaction);
        if (!out.cast) jutsusound::Sign(out.chain > 0 ? out.chain : 1, out.side);
        Log("one-hand seal: tip %d %s (forward %.0f deg, side %.0f deg); the chain: %s", out.chain > 0 ? out.chain : 1,
            onehandseal::TipName(out.accepted), out.fwd, out.sideDeg,
            onehandseal::ChainText(g_oneHand.chain()).c_str());
    }
    if (out.fizzled) {
        PulseHand(out.side >= 0 ? out.side : 0, 0.15f, 10000000, haptics::Category::Interaction);
        jutsusound::Fizzle();
        Log("one-hand seal: fizzle (no second tip in time, or no spell is these tips)");
    }
    if (out.cast) {
        PulseHand(out.side >= 0 ? out.side : 0, 0.9f, 120000000, haptics::Category::Interaction);
        if (out.fist) PulseHand(0, 0.9f, 120000000, haptics::Category::Interaction);
        Log("%s: CAST %s%s%s", out.fist ? "fist seal" : "one-hand seal", out.cast,
            out.empowered ? " (EMPOWERED: two hands)" : "", out.alone ? ", no other tip followed" : "");
        const std::string cast = out.cast;
        const std::string rec = jutsu::signs::kRecordSeal;
        if (cast.compare(0, rec.size(), rec) == 0) {
            RecordMade(jutsu::signs::Way::Seal, cast.substr(rec.size()), now);  // a recording (JutsuSigns.h), no cast
        } else {
            std::string effect;
            int level = 0;
            jutsu::signs::ParseLevelId(cast, &effect, &level);
            CastSpell(effect, now, out.empowered, out.fist || out.empowered ? 2 : out.side, level,
                      out.fist ? "the fist seal" : "the one-hand seal");
        }
    }
    if (out.cancelled != onehandseal::Cancel::None) {
        Log("one-hand seal: ends: %s%s%s", onehandseal::CancelName(out.cancelled),
            out.cancelled == onehandseal::Cancel::Busy ? ", " : "", out.busyWhy);
    }
    if (config.probe && out.seal) {
        static uint64_t lastProbe = 0;
        if (now - lastProbe >= 100) {
            lastProbe = now;
            Log("one-hand seal probe: the %s hand forward %+.1f side %+.1f deg, chain %d",
                out.side == 0 ? "left" : "right", out.fwd, out.sideDeg, out.chain);
        }
    }
    return out;
}

bool MakeVrMenuPanel() {
    vrmenupanel::Error error;
    if (vrmenupanel::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("vr menu: the panel is ready");
        return true;
    }
    Log("vr menu: the panel is NOT available, %s failed (0x%08X); the clap still opens and "
        "closes the menu (buzzes), nothing is shown",
        error.step, static_cast<unsigned>(error.result));
    return false;
}

// The VR menu's panel in this eye, last over its image (game/VrMenu.h).
void DrawVrMenu(const XrView& view) {
    const float alpha = g_vrMenu.alpha();
    if (!vrmenupanel::Ready() || !(alpha > 0.0f)) {
        return;
    }
    prompt::Eye eye;
    eye.position[0] = view.pose.position.x;
    eye.position[1] = view.pose.position.y;
    eye.position[2] = view.pose.position.z;
    eye.orientation[0] = view.pose.orientation.x;
    eye.orientation[1] = view.pose.orientation.y;
    eye.orientation[2] = view.pose.orientation.z;
    eye.orientation[3] = view.pose.orientation.w;
    eye.tanLeft = std::tan(view.fov.angleLeft);
    eye.tanRight = std::tan(view.fov.angleRight);
    eye.tanDown = std::tan(view.fov.angleDown);
    eye.tanUp = std::tan(view.fov.angleUp);
    float corners[4][4];
    const prompt::Panel& panel = g_vrMenu.panel();
    prompt::Corners(panel, eye, corners);
    vrmenupanel::Pointers pointers, stripPointers;
    for (int hand = 0; hand < 2; ++hand) {
        const vrmenu::Aim& aim = g_vrMenu.aim(hand);
        if (aim.banner) {  // on the first opening's strip
            stripPointers.dot[hand] = aim.onPanel;
            stripPointers.u[hand] = aim.u;
            stripPointers.v[hand] = aim.v;
            stripPointers.lit[hand] = aim.target == vrmenu::Target::DontShow;
            stripPointers.box[hand] = g_vrMenu.layout().dontShow;
            continue;
        }
        pointers.dot[hand] = aim.onPanel;
        pointers.u[hand] = aim.u;
        pointers.v[hand] = aim.v;
        pointers.lit[hand] = aim.target != vrmenu::Target::None;
        const vrmenu::Layout& layout = g_vrMenu.layout();
        pointers.box[hand] = aim.target == vrmenu::Target::Close ? layout.close
                             : aim.target == vrmenu::Target::Tab && aim.tab >= 0 &&
                                     aim.tab < vrmenu::kTabs
                                 ? layout.tabs[aim.tab]
                                 : vrmenu::TabBox();
    }
    vrmenupanel::Draw(g_list, corners, alpha, g_vrMenu.tab(), pointers);
    if (g_vrMenu.first()) {
        float stripCorners[4][4];
        prompt::Corners(vrmenu::BannerOf(panel), eye, stripCorners);
        vrmenupanel::DrawBanner(g_list, stripCorners, alpha, stripPointers);
    }
    // The rays, from each fingertip to its dot: a thin strip turned to face this eye.
    for (int hand = 0; hand < 2; ++hand) {
        const vrmenu::Aim& aim = g_vrMenu.aim(hand);
        const vrmenu::Ray& ray = g_vrMenuRay[hand];
        if (!aim.onPanel || !ray.valid) {
            continue;
        }
        prompt::Panel strip;
        if (!vrmenu::RayStrip(ray, aim.distance, eye.position, &strip)) {
            continue;
        }
        float rayCorners[4][4];
        prompt::Corners(strip, eye, rayCorners);
        vrmenupanel::DrawRay(g_list, rayCorners, alpha);
    }
}

// The gesture guard's stances (GestureGuard.h), each input frame after the clap and the seals:
// the clap (forming, held or let go: HandSigns.h's state), a one-hand seal (its hand) or the fist
// seal (both), and both hands closed into free fists (the player's own grips and triggers:
// Ibuki's or Raiken's chamber, the fist seal forming). The whistle is noted by PlayHorseCall.
// A 10 s line with the hold-offs counted, when there were any.
void NoteGestureOwners(const float grip[2], const float trigger[2]) {
    namespace gg = gestureguard;
    const uint64_t now = GetTickCount64();
    g_gestureGuard.Note(gg::Owner::Clap, g_handSigns.state() != handsigns::State::Idle ? gg::kBoth : 0, now);
    uint8_t seal = 0;
    if (g_oneHand.state() != onehandseal::State::Idle) {
        seal = g_oneHand.fist() ? gg::kBoth : gg::HandBit(g_oneHand.side());
    }
    g_gestureGuard.Note(gg::Owner::Seal, seal, now);
    const bool free[2] = {camera::HandFree(0), camera::HandFree(1)};
    g_gestureGuard.Note(gg::Owner::Fists, gg::BothFreeFists(grip, trigger, free) ? gg::kBoth : 0, now);
    // The war horn (ChallengeOverhaul.h): held to the lips it holds off the horse call and the
    // signs; the clap, a seal or the whistle hold it off (the pose job reads it, HornHeldOffBy).
    const uint64_t hornAt = g_hornHandsAt.load(std::memory_order_acquire);
    const uint8_t horn = hornAt && now >= hornAt && now - hornAt <= 300 ? g_hornHands.load(std::memory_order_relaxed) : 0;
    const int thumbs[2] = {ThumbDown(0), ThumbDown(1)};
    g_gestureGuard.Note(gg::Owner::Horn, gg::HornOwns(horn, thumbs), now);
    g_hornHeldBy.store(static_cast<int>(GuardOwner(gg::Gesture::Horn, -1, now)), std::memory_order_relaxed);
    for (int side = 0; side < 2; ++side) g_hornThumb[side].store(thumbs[side], std::memory_order_relaxed);
    int counts[gg::kGestures] = {};
    if (g_gestureGuard.Summary(now, counts)) {
        int total = 0;
        for (int k = 0; k < gg::kGestures; ++k) total += counts[k];
        if (total > 0) {
            Log("gesture guard 10 s: held off the horse call %d, the map scroll %d, the focus grip %d, a "
                "belt gadget %d, the clap and seals %d, Mushin's stance %d, the war horn %d (vr_input.txt "
                "gesture_guard %s)",
                counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[6],
                g_gestureGuard.settings().on ? "on" : "off");
        }
    }
}

// Raiken's stance (game/Raiken.h, RaikenGame.h): both fists closed and free, the thumbs on the
// thumb rests (where the controller has them), each fist chambered at its side of the ribs. The
// player's own grips and triggers (not the pad's: the fist gate strips a free fist's trigger).
// `blocked`: the VR menu or another overlay holds the hands.
void UpdateRaikenStance(bool blocked) {
    if (!g_actionsReady) {
        return;
    }
    raiken::PoseInput in;
    in.now = GetTickCount64();
    in.headValid = g_headPoseValid.load(std::memory_order_relaxed);
    for (int k = 0; k < 3; ++k) in.head[k] = g_headPosition[k].load(std::memory_order_relaxed);
    for (int k = 0; k < 4; ++k) in.headQ[k] = g_headOrientation[k].load(std::memory_order_relaxed);
    bool empty[2] = {}, fresh = false;
    {
        std::lock_guard lock(g_fistGateMutex);
        empty[0] = g_fistGateEmpty[0];
        empty[1] = g_fistGateEmpty[1];
        fresh = g_fistGateFeedTick != 0 && in.now - g_fistGateFeedTick <= 300;
    }
    for (int side = 0; side < 2; ++side) {
        const XrPath hand = g_handPaths[side];
        in.handValid[side] = g_handPoseValid[side].load(std::memory_order_relaxed);
        for (int k = 0; k < 3; ++k) in.hand[side][k] = g_handRaw[side][k].load(std::memory_order_relaxed);
        in.grip[side] = FloatState(g_gripAction, hand);
        in.trigger[side] = FloatState(g_triggerAction, hand);
        in.free[side] = !blocked && fresh && empty[side];
        // The thumbs: on the thumb rests, or on the sticks where there are none (ThumbSense.h).
        in.rest[side] = ThumbDown(side);
        in.thumbOn[side] = ThumbOn(side);
    }
    raiken::UpdateStance(in);
    // Mushin's stance (game/MushinStance.h, 2026-12-18): the same chamber with a weapon held (the
    // other hand a closed free fist, or on the handle); the L3 kick no longer begins Mushin.
    {
        namespace gg = gestureguard;
        mushinstance::PoseInput m;
        m.now = in.now;
        m.headValid = in.headValid;
        for (int k = 0; k < 3; ++k) m.head[k] = in.head[k];
        for (int k = 0; k < 4; ++k) m.headQ[k] = in.headQ[k];
        for (int side = 0; side < 2; ++side) {
            m.handValid[side] = in.handValid[side];
            for (int k = 0; k < 3; ++k) m.hand[side][k] = in.hand[side][k];
            for (int k = 0; k < 4; ++k) m.handQ[side][k] = g_handRawQ[side][k].load(std::memory_order_relaxed);
            m.grip[side] = in.grip[side];
            m.trigger[side] = in.trigger[side];
            m.weapon[side] = !blocked && camera::HandHoldsWeapon(side);
            m.second[side] = !blocked && camera::HandOnSecondGrip(side);
            m.free[side] = in.free[side] && camera::HandFree(side);
            m.rest[side] = in.rest[side];
        }
        const gg::Owner by = GuardOwner(gg::Gesture::MushinStance, -1, m.now);
        m.guarded = by != gg::Owner::Count;
        bool heldOff = false;
        const bool held = mushin::UpdateStance(m, &heldOff);
        if (heldOff) {
            GuardReport(gg::Gesture::MushinStance, by, -1, m.now, "Mushin's stance does not count");
        }
        g_gestureGuard.Note(gg::Owner::Blade, held ? gg::kBoth : 0, m.now);
    }
    // Ibuki (Ibuki.h): the same rib chamber with the thumbs off the rests fills Ki. Both hands
    // free fists by both tests (the fist gate's FREE FIST above and camera::HandFree): with a
    // weapon, a gadget or anything else in a hand it never fires.
    for (int side = 0; side < 2; ++side) in.free[side] = in.free[side] && camera::HandFree(side);
    ibuki::UpdatePose(in);
}

// The fist gate (game/FistGate.h): the player's grips and triggers as they reach the pad here
// (after the VR menu and the seal stance, which keep them from everything), the pose job's feed
// of which hands hold nothing. Logs the stance's start and end.
handtohand::Output UpdateFistGate(const input::GamepadState& pad, bool sparedOut[2]) {
    static handtohand::Gate gate;
    handtohand::Settings settings;
    bool on = false, empty[2] = {}, fresh = false;
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_fistGateMutex);
        settings = g_fistGateSettings;
        on = g_fistGateOn;
        empty[0] = g_fistGateEmpty[0];
        empty[1] = g_fistGateEmpty[1];
        fresh = g_fistGateFeedTick != 0 && now - g_fistGateFeedTick <= 300;
    }
    settings.on = settings.on && on;
    // In the saddle a hand at the reins is no free fist: its grip reaches them (Reins.h
    // SparesFistGate, bout 239: a rider closes his whole hand, grip and trigger, round a rein).
    bool spared[2] = {};
    {
        reins::Pose pose;
        {
            std::lock_guard lock(g_reinMutex);
            if (g_reinPoseTick != 0 && now - g_reinPoseTick <= 300) {
                pose = g_reinPose;
            }
        }
        for (int side = 0; side < 2; ++side) {
            spared[side] = settings.on && empty[side] &&
                           reins::SparesFistGate(g_reinConfig, pose, side);
            empty[side] = empty[side] && !spared[side];
            sparedOut[side] = spared[side];
        }
    }
    // The grips as the pad has them: past half, or nothing (the analog squeeze when known).
    float grip[2] = {pad.leftShoulder ? 1.0f : 0.0f, pad.rightShoulder ? 1.0f : 0.0f};
    for (int side = 0; side < 2 && g_actionsReady; ++side) {
        if (grip[side] > 0.0f) {
            grip[side] = FloatState(g_gripAction, g_handPaths[side]);
        }
    }
    const float trigger[2] = {pad.leftTrigger, pad.rightTrigger};
    const handtohand::Output out = gate.Update(grip, trigger, empty, fresh, now, settings);
    if (out.event == handtohand::Event::Entered) {
        Log("hand-to-hand: ENTERS the full stance (both hands free fists, grips %.2f/%.2f, "
            "triggers %.2f/%.2f): neither hand grabs",
            grip[0], grip[1], trigger[0], trigger[1]);
    } else if (out.event == handtohand::Event::Left) {
        Log("hand-to-hand: LEAVES the full stance (%s; left %s, right %s)",
            handtohand::WhyName(out.why), out.fist[0] ? "a fist" : "open",
            out.fist[1] ? "a fist" : "open");
    }
    // Each hand's free fist: it punches, its grip takes nothing.
    for (int side = 0; side < 2; ++side) {
        if (out.handEvent[side] == handtohand::Event::Entered) {
            Log("hand-to-hand: the %s hand is a FREE FIST (grip %.2f, trigger %.2f): it punches; "
                "its grip takes nothing (the %s hand %s)",
                side == 0 ? "left" : "right", grip[side], trigger[side],
                side == 0 ? "right" : "left", empty[1 - side] ? "is empty" : "keeps its weapon");
        } else if (out.handEvent[side] == handtohand::Event::Left) {
            Log("hand-to-hand: the %s hand is no free fist now (%s): no punches, its grip grabs "
                "again",
                side == 0 ? "left" : "right",
                !settings.on || !fresh ? "the gate is off or the hands are not known"
                : !empty[side]         ? "it holds something"
                                       : "it opened");
        }
    }
    // A grip pressed with the trigger at the reins: spared, logged (once a second at most).
    {
        static uint64_t sparedLogged = 0;
        static bool sparedWas[2] = {};
        for (int side = 0; side < 2; ++side) {
            const bool own = side == 0 ? pad.leftShoulder : pad.rightShoulder;
            const bool now2 = spared[side] && own && trigger[side] >= settings.enter;
            if (now2 && !sparedWas[side] && now - sparedLogged >= 1000) {
                sparedLogged = now;
                Log("hand-to-hand: the %s grip closes with its trigger at the reins (%s): the fist "
                    "gate lets it take them",
                    side == 0 ? "left" : "right", "in the saddle");
            }
            sparedWas[side] = now2;
        }
    }
    // An empty hand closing trigger-first: its grip's press was kept (once a second at most).
    static uint64_t formLogged = 0;
    static bool formWas[2] = {};
    for (int side = 0; side < 2; ++side) {
        const bool own = side == 0 ? pad.leftShoulder : pad.rightShoulder;
        const bool form = !out.punch[side] && out.suppress[side] && own;
        if (form && !formWas[side] && now - formLogged >= 1000) {
            formLogged = now;
            Log("hand-to-hand: the %s grip closes a fist (its trigger first): it takes nothing",
                side == 0 ? "left" : "right");
        }
        formWas[side] = form;
    }
    g_fistGateKnown.store(settings.on && fresh, std::memory_order_relaxed);
    g_fistStance.store(out.stance, std::memory_order_relaxed);
    g_fistClosedGate[0].store(out.fist[0], std::memory_order_relaxed);
    g_fistClosedGate[1].store(out.fist[1], std::memory_order_relaxed);
    g_fistPunchGate[0].store(out.punch[0], std::memory_order_relaxed);
    g_fistPunchGate[1].store(out.punch[1], std::memory_order_relaxed);
    g_fistGateTick.store(now, std::memory_order_relaxed);
    return out;
}

void PollActions(XrTime time) {
    if (!g_actionsReady) {
        return;
    }
    XrActiveActionSet active{g_actionSet, XR_NULL_PATH};
    XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    if (XR_FAILED(xrSyncActions(g_session, &sync))) {
        return;
    }
    ReadControllerOverlay();
    {
        // The intent layer (xr/Intents.h): its words, what the runtime bound, every raw press,
        // and crouch_direct's answer (also with no pad stepping, so its fallback is never lost).
        const uint64_t intentNow = GetTickCount64();
        ReadDirectAsks(intentNow);
        AuditBindings(intentNow);
        ReadRawEdges(intentNow);
        padinject::CheckCrouchAsk(intentNow);
        // vr_input.txt focus_on_input: a real press, a stick or a trigger pushed past half while
        // another window has the desktop's focus brings the game's window to the front (the
        // game pauses itself without it). Never without such an edge.
        {
            static bool wasPushed[6] = {};
            const char* what = nullptr;
            for (int k = kRawA; k <= kRawR3 && !what; ++k) {
                if (g_rawRose[k]) what = kRawSlots_[k].name;
            }
            const XrVector2f sticks[2] = {VectorState(g_stickAction, g_handPaths[0]),
                                          VectorState(g_stickAction, g_handPaths[1])};
            const bool pushed[6] = {
                sticks[0].x * sticks[0].x + sticks[0].y * sticks[0].y > 0.25f,
                sticks[1].x * sticks[1].x + sticks[1].y * sticks[1].y > 0.25f,
                FloatState(g_triggerAction, g_handPaths[0]) > 0.5f,
                FloatState(g_triggerAction, g_handPaths[1]) > 0.5f,
                FloatState(g_gripAction, g_handPaths[0]) > 0.5f,
                FloatState(g_gripAction, g_handPaths[1]) > 0.5f,
            };
            static const char* const kPushed[6] = {"the left stick", "the right stick",
                                                    "the left trigger", "the right trigger",
                                                    "the left grip", "the right grip"};
            for (int k = 0; k < 6; ++k) {
                if (pushed[k] && !wasPushed[k] && !what) what = kPushed[k];
                wasPushed[k] = pushed[k];
            }
            input::FocusOnInput(what != nullptr, what);
        }
    }
    UpdateThumbSense(GetTickCount64());  // before every gesture that reads the thumbs
    UpdateSense(GetTickCount64());       // PSVR2 Sense controllers (SenseControls.h)

    input::GamepadState pad{};
    pad.a = BoolState(g_aAction, g_handPaths[1]);
    {
        // A held for 2 s in a cutscene skips it (docs/CUTSCENE-SKIP.md): while it is held there,
        // the game does not get it; a quick press still reaches the game, as a tap.
        bool tapA = false;
        const bool skipCancel = BoolState(g_bAction, g_handPaths[1]) ||
                                BoolState(g_menuAction, g_handPaths[0]);
        // Bout 173: a scene that waits for the player to press or hold A (its prompt is not
        // seen in VR) never got the A while the skip held it back: the mission was stuck.
        // A always reaches the game now; holding it 2 s still skips.
        cutsceneskip::OnInput(pad.a, &tapA, skipCancel);
    }
    pad.b = BoolState(g_bAction, g_handPaths[1]);
    // X and Y are on the left controller. Reading them with the right-hand path
    // always returned false.
    pad.x = BoolState(g_xAction, g_handPaths[0]);
    pad.y = BoolState(g_yAction, g_handPaths[0]);
    pad.start = BoolState(g_menuAction, g_handPaths[0]);
    // The stick clicks as read, then through the L3 + R3 chord (xr/StickChord.h): both
    // together show or hide the debug panel and reach nothing else; one alone goes on as before
    // (held back up to 50 ms while the other may come). Everything below reads the chord's.
    const bool rawL3 = BoolState(g_leftStickClickAction, g_handPaths[0]);
    const bool rawR3 = BoolState(g_rightStickClickAction, g_handPaths[1]);
    static stickchord::Chord stickChord;
    const stickchord::Output clicks = stickChord.Update(rawL3, rawR3, GetTickCount64());
    static uint64_t chordTick = 0;  // the pad intents: an L3 the chord took
    if (clicks.toggle) {
        chordTick = GetTickCount64();
        intentlayer::Begin(intents::Intent::DebugPanel,
                           "both stick clicks within 50 ms (/user/hand/left|right/input/thumbstick/click)");
        intentlayer::End(intents::Intent::DebugPanel, intents::Result::Done,
                         "the debug panel shown or hidden; neither click reaches the game");
        debugpanellayer::ToggleShown();
        villagescapture::NoteChord();  // villages_capture.txt: "here" (nothing without the switch)
        PulseHand(0, 0.4f, 40000000, haptics::Category::Menu);
        PulseHand(1, 0.4f, 40000000, haptics::Category::Menu);
    }
    pad.leftThumb = clicks.l3;  // run, gallop
    // The owner's jank mark (2026-12-05): both stick clicks down together, twice within 1.5 s,
    // writes "JANK MARK n" in the log and buzzes both hands. It reads the clicks as pressed (the
    // chord keeps them from the game, and each chord also shows or hides the debug panel).
    {
        static bool wasBoth = false;
        static uint64_t firstAt = 0;
        static int marks = 0;
        const bool right = clicks.r3;
        if (right) g_rightClickTick.store(GetTickCount64(), std::memory_order_relaxed);
        const bool both = rawL3 && rawR3;
        const uint64_t now = GetTickCount64();
        if (both && !wasBoth) {
            if (firstAt != 0 && now - firstAt <= 1500) {
                ++marks;
                firstAt = 0;
                Log("JANK MARK %d: the player marked something wrong here (both stick clicks, twice)",
                    marks);
                PulseHand(0, 1.0f, 150000000);
                PulseHand(1, 1.0f, 150000000);
            } else {
                firstAt = now;
            }
        }
        wasBoth = both;
    }
    pad.leftTrigger = FloatState(g_triggerAction, g_handPaths[0]);
    pad.rightTrigger = FloatState(g_triggerAction, g_handPaths[1]);
    pad.leftShoulder = FloatState(g_gripAction, g_handPaths[0]) > 0.5f;
    pad.rightShoulder = FloatState(g_gripAction, g_handPaths[1]) > 0.5f;
    PadSources sources;  // who put LT or LB down, for the log in ViGEmGamepad.cpp
    sources.Note("the player's own trigger or grip", pad);
    // The VR menu first (docs/VR-MENU.md): a clap being made, or the menu open, keeps the
    // grips and triggers (and the B that closed it) from everything below and from the game.
    // The player's own buttons as read (the in-game VR menu, and the game's own menus: past
    // everything of the mod's that keeps them from the game).
    const bool menuButton = pad.start;
    const bool rawA = pad.a, rawB = pad.b, rawX = pad.x, rawY = pad.y;
    const float rawTrigger[2] = {pad.leftTrigger, pad.rightTrigger};
    const bool rawShoulder[2] = {pad.leftShoulder, pad.rightShoulder};
    ingamemenu::XrOut inGame;
    vrmenu::Output menu;
    // A menu has the pad (menugrip::Keep, below): the mod's grips stay as they were before it.
    bool menuHoldsGrips = false;
    bool gameMenuUp = false;  // a game menu is up (the D-pad navigates it: never an intent's ask)
    {
        const float grip[2] = {FloatState(g_gripAction, g_handPaths[0]),
                               FloatState(g_gripAction, g_handPaths[1])};
        for (int side = 0; side < 2; ++side) {
            g_gripValue[side].store(grip[side], std::memory_order_relaxed);
            g_gripValueTick[side].store(GetTickCount64(), std::memory_order_relaxed);
            g_triggerValue[side].store(side == 0 ? pad.leftTrigger : pad.rightTrigger,
                                       std::memory_order_relaxed);
        }
        const float trigger[2] = {pad.leftTrigger, pad.rightTrigger};
        menu = UpdateVrMenu(grip, trigger, pad.b, VectorState(g_stickAction, g_handPaths[1]).x,
                            time);
        // The seal stance (HandSigns.h): its clap forming, the stance, and until let go after.
        // Not while the in-game VR menu is up (its lasers click with the triggers).
        static constexpr float kNoHands[2] = {0.0f, 0.0f};
        const bool inGameUp = ingamemenu::Shown();
        const handsigns::Output signs = UpdateHandSigns(inGameUp ? kNoHands : grip, inGameUp ? kNoHands : trigger);
        if (signs.blockHands) {
            pad.leftShoulder = pad.rightShoulder = false;
            pad.leftTrigger = pad.rightTrigger = 0.0f;
        }
        // The one-hand seal (OneHandSeal.h): any free fist, thumb on the rest, at the chest, then tipped.
        const onehandseal::Output oneHand =
            UpdateOneHandSeal(inGameUp ? kNoHands : grip, inGameUp ? kNoHands : trigger,
                              g_handSigns.state() != handsigns::State::Idle);
        PublishSignPoses(oneHand);  // both ways' finger shapes (SignPose.h)
        if (oneHand.block[0]) {
            pad.leftShoulder = false;
            pad.leftTrigger = 0.0f;
        }
        if (oneHand.block[1]) {
            pad.rightShoulder = false;
            pad.rightTrigger = 0.0f;
        }
        NoteGestureOwners(grip, trigger);  // the gesture guard's stances (GestureGuard.h)
        if (menu.blockHands || menu.blockPad) {
            pad.leftShoulder = pad.rightShoulder = false;
            pad.leftTrigger = pad.rightTrigger = 0.0f;
        }
        if (menu.blockB || menu.blockPad) {
            pad.b = false;
        }
        if (menu.blockPad) {
            pad.a = pad.x = pad.y = pad.leftThumb = false;
        }
        // The VR main menu (game/VrMainMenuGame.h): while its panel is up in the boot's realm,
        // the lasers, sticks and buttons are its, and nothing reaches the game.
        vrmainmenu::XrIn boot;
        boot.realm = mainmenuxr::BootShown();
        if (boot.realm) {
            boot.ray[0] = PointerRay(0, time);
            boot.ray[1] = PointerRay(1, time);
            boot.trigger[0] = pad.leftTrigger;
            boot.trigger[1] = pad.rightTrigger;
            const XrVector2f leftStick = VectorState(g_stickAction, g_handPaths[0]);
            const XrVector2f rightStick = VectorState(g_stickAction, g_handPaths[1]);
            boot.stickY = std::fabs(leftStick.y) > std::fabs(rightStick.y) ? leftStick.y : rightStick.y;
            boot.a = pad.a || pad.x;
            boot.b = pad.b || pad.y;
            boot.headValid = g_headPoseValid.load(std::memory_order_relaxed);
            for (int i = 0; i < 3; ++i) boot.head[i] = g_headPosition[i].load(std::memory_order_relaxed);
            for (int i = 0; i < 4; ++i) boot.headQ[i] = g_headOrientation[i].load(std::memory_order_relaxed);
            static uint64_t lastBootUs = 0;
            const uint64_t nowUs = GetTickCount64() * 1000;
            boot.dt = lastBootUs && nowUs > lastBootUs ? static_cast<float>(nowUs - lastBootUs) * 1.0e-6f : 0.0f;
            lastBootUs = nowUs;
            boot.bgra = mainmenuxr::Bgra();
        }
        const vrmainmenu::XrOut bootMenu = vrmainmenu::XrUpdate(boot);
        for (int side = 0; side < 2; ++side) {
            if (bootMenu.pulse[side] > 0.0f) {
                PulseHand(side, bootMenu.pulse[side], bootMenu.pulseNs[side], haptics::Category::Menu);
            }
        }
        if (bootMenu.shown) {
            pad = input::GamepadState{};
            menu.blockPad = true;  // the sticks too, below
        }
        // The in-game VR menu on the menu button (game/InGameMenuGame.h, menu_button.txt): the
        // button opens and closes it and reaches the game only as menu_button.txt says; while it
        // is up (and until everything is let go after) the game gets a neutral pad.
        ingamemenu::XrIn ig;
        ig.button = menuButton;
        ig.bootMenu = bootMenu.shown || boot.realm;
        ig.guideOpen = g_vrMenu.open();
        ig.gameMenu = mainmenu::GameMenuUp(&ig.gameMenuCount, &ig.gameMenuScreen);
        gameMenuUp = ig.gameMenu;
        ig.timeScale = blockhit::GameTimeScale();
        ig.cutscene = CutsceneDetected() || clockslot::CutsceneNow(GetTickCount64());
        ig.ray[0] = PointerRay(0, time);
        ig.ray[1] = PointerRay(1, time);
        ig.trigger[0] = rawTrigger[0];
        ig.trigger[1] = rawTrigger[1];
        {
            const XrVector2f leftStick = VectorState(g_stickAction, g_handPaths[0]);
            const XrVector2f rightStick = VectorState(g_stickAction, g_handPaths[1]);
            ig.stickY = std::fabs(leftStick.y) > std::fabs(rightStick.y) ? leftStick.y : rightStick.y;
            ig.stickX = std::fabs(leftStick.x) > std::fabs(rightStick.x) ? leftStick.x : rightStick.x;
        }
        ig.a = rawA || rawX;
        ig.b = rawB || rawY;
        ig.down.a = ig.a;
        ig.down.b = ig.b;
        for (int side = 0; side < 2; ++side) {
            ig.down.trigger[side] = rawTrigger[side] > 0.3f;
            ig.down.grip[side] = grip[side] > 0.5f;
        }
        ig.headValid = g_headPoseValid.load(std::memory_order_relaxed);
        for (int i = 0; i < 3; ++i) ig.head[i] = g_headPosition[i].load(std::memory_order_relaxed);
        for (int i = 0; i < 4; ++i) ig.headQ[i] = g_headOrientation[i].load(std::memory_order_relaxed);
        {
            static uint64_t lastUs = 0;
            const uint64_t nowUs = GetTickCount64() * 1000;
            ig.dt = lastUs && nowUs > lastUs ? static_cast<float>(nowUs - lastUs) * 1.0e-6f : 0.0f;
            lastUs = nowUs;
        }
        ig.bgra = mainmenuxr::Bgra();
        inGame = ingamemenu::XrUpdate(ig);
        for (int side = 0; side < 2; ++side) {
            if (inGame.pulse[side] > 0.0f) {
                PulseHand(side, inGame.pulse[side], inGame.pulseNs[side], haptics::Category::Menu);
            }
        }
        if (!bootMenu.shown) pad.start = inGame.startToGame;
        if (inGame.pressedStart) g_startPress.store(GetTickCount64(), std::memory_order_relaxed);
        if (inGame.shown) {
            pad = input::GamepadState{};
            menu.blockPad = true;
        } else if (inGame.holdPad) {
            // Closed: only the buttons down at the close stay off the pad, each until its own
            // release (InGameMenu.h LetGo). The sticks are the game's: walking comes back at once.
            const ingamemenu::Buttons& held = inGame.held;
            if (held.a) pad.a = pad.x = false;
            if (held.b) pad.b = pad.y = false;
            if (held.trigger[0]) pad.leftTrigger = 0.0f;
            if (held.trigger[1]) pad.rightTrigger = 0.0f;
            if (held.grip[0]) pad.leftShoulder = false;
            if (held.grip[1]) pad.rightShoulder = false;
        }
        // A grip still held from the menu grabs nothing until let go (MenuGrip.h keeps the mod's).
        menuHoldsGrips = menu.blockHands || menu.blockPad || bootMenu.shown || inGame.shown ||
                         inGame.held.grip[0] || inGame.held.grip[1];
    }
    // The fist gate (game/FistGate.h, hand_to_hand.txt fist_gate): a free fist's grip takes
    // nothing and its trigger stays off the game's pad; an empty hand closing trigger-first takes
    // nothing either. The other hand, with its weapon, is untouched. The fists keep the real
    // grips and triggers (g_fistGripTick, g_triggerTick).
    const bool ownGrip[2] = {pad.leftShoulder, pad.rightShoulder};
    const float ownTrigger[2] = {pad.leftTrigger, pad.rightTrigger};
    bool atReins[2] = {};
    handtohand::Output gate = UpdateFistGate(pad, atReins);
    UpdateRaikenStance(menuHoldsGrips);  // Raiken's stance (Raiken.h)
    // A hand on the reins, or an empty one gripping at them in the saddle: its trigger closes the
    // fist round the rein, and stays off the game's pad as a free fist's does (bout 239: grip and
    // trigger round a rein must not swing or aim).
    for (int side = 0; side < 2; ++side) {
        gate.stripTrigger[side] =
            gate.stripTrigger[side] || (atReins[side] && ownGrip[side]) || ReinHeld(side);
    }
    // Onibi's fire in a hand (OnibiGame.h): its grip closes round the fire and takes nothing else.
    for (int side = 0; side < 2; ++side) gate.suppress[side] = gate.suppress[side] || onibi::InHand(side);
    // Ikazuchi's aim (IkazuchiGame.h): the trigger that calls the bolt is not the game's.
    for (int side = 0; side < 2; ++side) {
        if (ikazuchi::KeepsTrigger(side, ownTrigger[side] > 0.05f)) gate.stripTrigger[side] = true;
    }
    if (gate.suppress[0]) pad.leftShoulder = false;
    if (gate.suppress[1]) pad.rightShoulder = false;
    if (gate.stripTrigger[0]) pad.leftTrigger = 0.0f;
    if (gate.stripTrigger[1]) pad.rightTrigger = 0.0f;
    sources.Note("the fist gate", pad);
    TakeReins(&pad);  // reins.txt: a grip that holds the reins reaches nothing else (Reins.h)
    sources.Note("the reins", pad);
    // A menu never takes a weapon out of a hand (xr/MenuGrip.h; 2026-12-10, the VR menu dropped
    // the held tanto at 14:31:09.746): the mod's grips are kept through it. The game's pad is not.
    {
        static menugrip::Keep keep;
        const bool player[2] = {pad.leftShoulder, pad.rightShoulder};
        bool held[2] = {};
        const bool keptBefore[2] = {keep.kept(0), keep.kept(1)};
        keep.Update(menuHoldsGrips, player, held);
        for (int side = 0; side < 2; ++side) {
            if (keptBefore[side] && !keep.kept(side) && !menuHoldsGrips) {
                Log("input: the %s grip is the player's again after a menu (kept through it)",
                    side == 0 ? "left" : "right");
            }
        }
        g_gripTick[0].store(held[0] ? GetTickCount64() : 0, std::memory_order_relaxed);
        g_gripTick[1].store(held[1] ? GetTickCount64() : 0, std::memory_order_relaxed);
    }
    for (int side = 0; side < 2; ++side) {
        const bool fistGrip = (side == 0 ? pad.leftShoulder : pad.rightShoulder) ||
                              (gate.suppress[side] && ownGrip[side]);
        g_fistGripTick[side].store(fistGrip ? GetTickCount64() : 0, std::memory_order_relaxed);
        const float trigger = gate.stripTrigger[side] ? ownTrigger[side]
                              : side == 0              ? pad.leftTrigger
                                                       : pad.rightTrigger;
        g_triggerTick[side].store(trigger > 0.5f ? GetTickCount64() : 0, std::memory_order_relaxed);
    }
    const bool grips[2] = {pad.leftShoulder, pad.rightShoulder};  // the player's own
    {
        // The player's own presses, before anything blocks or adds one.
        static bool startWas = false, yWas = false;
        const uint64_t now = GetTickCount64();
        if (pad.start && !startWas) {
            g_startPress.store(now, std::memory_order_relaxed);
        }
        if (pad.y && !yWas) {
            g_yPress.store(now, std::memory_order_relaxed);
        }
        startWas = pad.start;
        yWas = pad.y;
        g_leftTriggerTick.store(pad.leftTrigger > 0.2f ? now : 0, std::memory_order_relaxed);
    }
    g_stickClickTick.store(pad.leftThumb ? GetTickCount64() : 0, std::memory_order_relaxed);
    const bool rests = LeftThumbRests(pad.leftThumb);
    g_stickTouchTick.store(pad.leftThumb || rests ? GetTickCount64() : 0,
                           std::memory_order_relaxed);
    XrVector2f left = VectorState(g_stickAction, g_handPaths[0]);
    XrVector2f right = VectorState(g_stickAction, g_handPaths[1]);
    if (menu.blockPad) {  // the right stick turns the menu's tabs; Jin stands
        left = XrVector2f{0.0f, 0.0f};
        right = XrVector2f{0.0f, 0.0f};
    }
    pad.leftStickX = left.x;
    pad.leftStickY = left.y;
    roommove::SetStick(std::sqrt(left.x * left.x + left.y * left.y));
    g_leftStickAmount.store(std::sqrt(left.x * left.x + left.y * left.y), std::memory_order_relaxed);
    g_leftStickUp.store(left.y, std::memory_order_relaxed);
    // The stick goes through unrotated. The game moves Jin relative to the main
    // view, which already faces where the player looks (measured 2026-11-29: with
    // a gaze correction here, travel was off by exactly that correction).
    static uint64_t lastStickLog = 0;
    const uint64_t stickNow = GetTickCount64();
    if (left.x * left.x + left.y * left.y > 0.25f && stickNow - lastStickLog >= 1000) {
        lastStickLog = stickNow;
        Log("input: move stick=(%.2f,%.2f) angle=%.1f deg (counter-clockwise from forward)",
            left.x, left.y, std::atan2(-left.x, left.y) * 57.2957795f);
    }
    ReadComfort();
    const bool gameplay = ShowingGameplay();
    // Right stick click: tap for R3, hold to recenter, or hold and push the left
    // stick for the D-pad (see StickShift.h).
    static StickShift stickShift;
    const StickShift::Output shift =
        stickShift.Update(clicks.r3, left.x, left.y,
                          GetTickCount64());
    // Every right stick click accounted for (the intent layer): what it turned out to be.
    static uint64_t r3TapHeldMs = 0;
    if (shift.ended != ClickEnd::None) {
        Log("input: the right stick click let go after %llu ms: %s",
            static_cast<unsigned long long>(shift.heldMs), ClickEndName(shift.ended));
        if (shift.ended == ClickEnd::Tap) r3TapHeldMs = shift.heldMs;
    }
    if (shift.recenter) {
        intentlayer::Begin(intents::Intent::Recenter,
                           "the right stick click (/user/hand/right/input/thumbstick/click) held 0.8 s");
        intentlayer::End(intents::Intent::Recenter, intents::Result::Done, "the view recentered");
    }
    pad.rightStickX = right.x;
    pad.rightStickY = right.y;
    // With a D-pad held the right stick is the game's (its sheathe gesture), never a snap.
    if (!StickShift::StickToGame(shift) &&
        SnapTurnStick(right.x, right.y, gameplay, stickNow)) {
        pad.rightStickX = 0.0f;  // snap turn: the view turns by itself, not the game's camera
    } else if (std::fabs(right.x) > 0.15f) {
        g_turnPush.store(right.x, std::memory_order_relaxed);
        g_turnTick.store(GetTickCount64(), std::memory_order_relaxed);
    }
    if (shift.recenter) {
        RequestRecenter();
        PulseHand(1, 0.6f, 120000000, haptics::Category::Menu);  // 120 ms
    }
    if (shift.blockMove) {
        pad.leftStickX = 0.0f;
        pad.leftStickY = 0.0f;
    }
    // The comfort vignette follows the sticks that move and turn Jin (comfort_vignette.txt).
    UpdateVignette(shift.blockMove ? 0.0f : std::hypot(left.x, left.y), right.x, gameplay,
                   stickNow);
    UpdateCombatSting(gameplay);  // the combat sting at a fight's start (combat_fx.txt)
    UpdatePeripheralCues(gameplay);  // seen, targeted, hit at the view's edge (peripheral_cues.txt)
    SteerByReins(&pad);  // reins.txt: held, the hands give the stick, steered as the player's
    // Pulling back on the horse (see HorseBack.h). After the D-pad, which comes first.
    {
        static HorseBack horseBack;
        static LARGE_INTEGER last{};
        LARGE_INTEGER time{}, frequency{};
        QueryPerformanceCounter(&time);
        QueryPerformanceFrequency(&frequency);
        const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                            static_cast<double>(frequency.QuadPart));
        last = time;
        const uint64_t rideTick = g_rideTick.load(std::memory_order_acquire);
        const bool riding = rideTick != 0 && GetTickCount64() - rideTick <= 200;
        const float speed = g_rideSpeed.load(std::memory_order_relaxed);
        const HorseBack::Mode before = horseBack.mode();
        static uint64_t lastClick = 0;
        const uint64_t clickNow = GetTickCount64();
        if (pad.leftThumb) {
            lastClick = clickNow;
        }
        const bool galloping = lastClick != 0 && clickNow - lastClick <= 500;
        const HorseBack::Output horse =
            horseBack.Update(riding, speed, pad.leftStickX, pad.leftStickY, dt, galloping);
        if (horseBack.mode() != before) {
            Log("horse: %s (stick %.2f,%.2f -> %.2f,%.2f, %.0f cm/s)",
                horseBack.mode() == HorseBack::Mode::Stopping  ? "STOPPING"
                : horseBack.mode() == HorseBack::Mode::Walking ? "WALKING"
                                                               : "off",
                pad.leftStickX, pad.leftStickY, horse.x, horse.y, speed);
        }
        g_horsePull.store(horseBack.mode() == HorseBack::Mode::Walking    ? 2
                          : horseBack.mode() == HorseBack::Mode::Stopping ? 1
                                                                          : 0,
                          std::memory_order_relaxed);
        // Once when it starts to walk, then its speed twice a second.
        static bool wasMoving = false;
        static uint64_t lastWalkLog = 0;
        const bool walking = horseBack.mode() == HorseBack::Mode::Walking;
        const bool moving = walking && horseBack.moving();
        const uint64_t walkNow = GetTickCount64();
        if (walking && (moving != wasMoving || walkNow - lastWalkLog >= 500)) {
            lastWalkLog = walkNow;
            Log("horse: %s push=%.2f, %.0f cm/s",
                moving && !wasMoving ? "MOVES at" : moving ? "walking," : "raising,",
                horseBack.push(), speed);
        }
        wasMoving = moving;
        pad.leftStickX = horse.x;
        pad.leftStickY = horse.y;
        if (horse.blockClick) {
            pad.leftThumb = false;
        }
    }
    if (pad.b) {
        g_dodgeTick.store(GetTickCount64(), std::memory_order_relaxed);
    }
    if (std::hypot(pad.leftStickX, pad.leftStickY) > 0.25f) {
        g_moveAngle.store(std::atan2(-pad.leftStickX, pad.leftStickY),
                          std::memory_order_relaxed);
        g_moveTick.store(GetTickCount64(), std::memory_order_relaxed);
    }
    // On the horse the left stick alone steers: forward is the horse's forward, whichever
    // way the player looks (RideSteer.h). After the angle above, which stays the player's.
    // A forward push holds a heading in the world, and a push past the straight band
    // turns it (RideAim); the stick is sent toward that heading. Backing up (HorseBack),
    // a pull past 110 degrees and ride_steer.txt with a rate of 0 steer from the horse.
    {
        static RideAim rideAim;
        static LARGE_INTEGER last{};
        LARGE_INTEGER time{}, frequency{};
        QueryPerformanceCounter(&time);
        QueryPerformanceFrequency(&frequency);
        const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                            static_cast<double>(frequency.QuadPart));
        last = time;
        const uint64_t steerTick = g_rideSteerTick.load(std::memory_order_acquire);
        if (steerTick != 0 && GetTickCount64() - steerTick <= 200 &&
            g_rideByStick.load(std::memory_order_relaxed)) {
            const float playerX = pad.leftStickX, playerY = pad.leftStickY;
            const float horse = g_rideHorse.load(std::memory_order_relaxed);
            const float view = g_rideView.load(std::memory_order_relaxed);
            float aim = NAN;
            if (g_horsePull.load(std::memory_order_relaxed) == 0) {
                SteerTuning tuning;
                {
                    std::lock_guard lock(g_steerMutex);
                    tuning = g_steerTuning;
                }
                aim = rideAim.Update(playerX, playerY, horse, dt, tuning);
            } else {
                rideAim.Reset();
            }
            if (std::isfinite(aim)) {
                AimStick(playerX, playerY, aim, view, &pad.leftStickX, &pad.leftStickY);
                g_rideAim.store(aim, std::memory_order_relaxed);
                g_rideAimTick.store(GetTickCount64(), std::memory_order_release);
            } else {
                TurnStick(playerX, playerY, g_rideSteer.load(std::memory_order_relaxed),
                          &pad.leftStickX, &pad.leftStickY);
                g_rideAimTick.store(0, std::memory_order_release);
            }
            static uint64_t lastRideLog = 0;
            const uint64_t rideNow = GetTickCount64();
            if (rideNow - lastRideLog >= 1000) {
                lastRideLog = rideNow;
                const RideAim::State state = rideAim.state();
                Log("ride: stick (%.2f,%.2f) sent as (%.2f,%.2f), horse heading %.0f, camera "
                    "yaw %.0f, %s %.0f deg",
                    playerX, playerY, pad.leftStickX, pad.leftStickY, horse * 57.2957795f,
                    view * 57.2957795f,
                    state == RideAim::State::Turning    ? "turning, aim"
                    : state == RideAim::State::Straight ? "holding straight, aim"
                                                        : "steered from the horse, aim",
                    std::isfinite(aim) ? aim * 57.2957795f : horse * 57.2957795f);
            }
        } else {
            rideAim.Reset();
            g_rideAimTick.store(0, std::memory_order_release);
        }
    }
    // The right stick click's tap (the owner, 2026-12-06): the crouch's. Whose the tap is, is
    // decided in one place (R3Tap.h): Chi-Homura's grip first (ChiHomuraGame.h); then Kage-Kubi
    // may take it (the tanto in the right hand or at the hip): the pose job looks for its target
    // and gives it back to the crouch when there is none (kagekubi::TakeCrouchBack, the next
    // update). A crouch tap goes to the crouch's one decision (game/Crouch.h, run on each image of
    // Jin: CameraProbe.cpp KeepCrouch), which asks for a press of the game's toggle here when what
    // is wanted and what the game has differ (sneak::TakePress). The hold (recenter) and the hold
    // with the left stick (the D-pad) are StickShift's, as before.
    {
        static bool r3Was = false;
        static crouch::TapGate tapGate;
        const auto crouchTap = [&](const char* who) {
            const uint64_t tapNow = GetTickCount64();
            if (!tapGate.Allow(tapNow)) {
                Log("crouch: %s within %llu ms of the last tap: the same tap, dropped (no double "
                    "toggle)",
                    who, static_cast<unsigned long long>(crouch::kTapDebounceMs));
                intentlayer::End(intents::Intent::Crouch, intents::Result::Refused,
                                 "a second tap within 150 ms: one tap");
                return;
            }
            if (sneak::DecisionFresh() && intentlayer::Current().crouchFast && !sneak::FastPending() &&
                !g_crouchPresser.stopping()) {
                // vr_input.txt crouch_fast (Crouch.h FastAct): the decision's last image is plain,
                // so the tap's press is plain: pressed now, the decision told on its next image.
                crouch::Decision::Snap snap;
                uint64_t age = 0;
                if (sneak::LatestDecision(&snap, &age)) {
                    const crouch::Act act = crouch::FastAct(snap, age);
                    const float speed = roommove::JinSpeed();
                    const bool running = std::isfinite(speed) && speed >= sneak::kRunSpeed;
                    if (act != crouch::Act::None && !(act == crouch::Act::Crouch && running &&
                                                      sneak::RunCrouchOn())) {
                        sneak::PostFastTap(act == crouch::Act::Crouch ? 1 : 0);
                        intentlayer::Step(intents::Intent::Crouch,
                                          act == crouch::Act::Crouch
                                              ? "the fast tap: PRESS to crouch at once (the decision's "
                                                "last image plain)"
                                              : "the fast tap: PRESS to stand up at once (the "
                                                "decision's last image plain)");
                        Log("crouch: %s: the fast tap: PRESS to %s at once (the decision's image %llu ms "
                            "old: the game's crouch believed %s, nothing blocks; crouch_fast)",
                            who, crouch::ActName(act), static_cast<unsigned long long>(age),
                            snap.belief == 1 ? "crouched" : "standing");
                        input::ToggleCrouch(crouch::ActName(act));
                        return;
                    }
                }
            }
            if (sneak::DecisionFresh()) {
                intentlayer::Step(intents::Intent::Crouch, "the crouch's decision (the next image of Jin)");
                sneak::PostTap();
                return;
            }
            intentlayer::Step(intents::Intent::Crouch,
                              "no image of Jin for 0.5 s: the game's toggle at once");
            // No image of Jin lately (a load, a menu, the view off): the decision cannot run, so
            // the tap presses the game's toggle itself, as before.
            Log("crouch: %s: the decision has not run for 0.5 s: the game's toggle pressed at once",
                who);
            input::ToggleCrouch("either way (not known)");
        };
        if (shift.r3 && !r3Was) {
            {
                char source[160];
                std::snprintf(source, sizeof(source),
                              "the right stick click (/user/hand/right/input/thumbstick/click), a tap "
                              "of %llu ms",
                              static_cast<unsigned long long>(r3TapHeldMs));
                intentlayer::Begin(intents::Intent::Crouch, source);
            }
            r3tap::Why why = r3tap::Why::Ask;
            if (chihomura::TakeClick()) {
                Log("r3: the tap goes to %s (%s): no crouch", chihomura::kName,
                    r3tap::WhyText(r3tap::Why::ChiGrip));
                intentlayer::End(intents::Intent::Crouch, intents::Result::Taken,
                                 "Chi-Homura's grip: the blade lit, no crouch");
            } else if (kagekubi::TakeClick(&why) == r3tap::Owner::Ask) {
                Log("r3: %s: decided on the next image", r3tap::WhyText(why));
                intentlayer::Step(intents::Intent::Crouch, "Kage-Kubi's checks (its target, the next image)");
            } else {
                Log("r3: crouch (%s)", r3tap::WhyText(why));
                crouchTap("the right stick click's tap");
            }
        }
        if (kagekubi::TakeCrouchBack()) {
            intentlayer::Step(intents::Intent::Crouch, "no Kage-Kubi target: the crouch's");
            crouchTap("Kage-Kubi's tap with no target");  // the pose job's "r3: crouch (...)"
        }
        r3Was = shift.r3;
        {
            static uint64_t pressTick = 0;
            const uint64_t tick = GetTickCount64();
            const float dt = pressTick == 0 ? 0.0f : static_cast<float>(tick - pressTick) / 1000.0f;
            pressTick = tick;
            const float speed = roommove::JinSpeed();
            const int asked = sneak::TakePress();
            if (asked != 0) {
                const crouch::Act act = asked == 1 ? crouch::Act::Crouch : crouch::Act::Stand;
                const crouch::Press p = g_crouchPresser.Ask(act, speed, sneak::RunCrouchOn());
                if (p == crouch::Press::Stopping) {
                    intentlayer::Step(intents::Intent::Crouch, "at a run: the move stick let go first");
                } else if (p == crouch::Press::Cancelled) {
                    intentlayer::End(intents::Intent::Crouch, intents::Result::Done,
                                     "a stand-up while it waited at a run: nothing pressed");
                }
                if (p == crouch::Press::Now) input::ToggleCrouch(crouch::ActName(act));
                if (p != crouch::Press::None) {
                    Log("crouch: the press to %s: %s (%.0f cm/s, the stick %.2f)",
                        crouch::ActName(act), crouch::PressName(p), speed,
                        std::hypot(left.x, left.y));
                }
            }
            bool letGo = false;
            if (g_crouchPresser.Update(dt, speed, &letGo) == crouch::Press::AfterStop) {
                Log("crouch: the press to crouch: %s after %.0f ms with the stick let go (%.0f "
                    "cm/s now)",
                    crouch::PressName(crouch::Press::AfterStop),
                    g_crouchPresser.stopped() * 1000.0f, speed);
                input::ToggleCrouch(crouch::ActName(crouch::Act::Crouch));
            }
            if (letGo) {
                pad.leftStickX = 0.0f;
                pad.leftStickY = 0.0f;
            }
        }
        pad.rightThumb = false;  // the game's R3 no longer comes from the tap
    }
    // The D-pad (the right stick click held, the left stick pushed): an intent each. The heal and
    // the horse call are asked of the game by key first (vr_input.txt intents, heal_direct,
    // horse_call_direct), the D-pad only if it says no; the others are their D-pad buttons.
    {
        namespace da = directask;
        static Dpad was = Dpad::None;
        static bool routed = false;  // this hold's intent was asked of the game: its bit is kept
        static da::Flow flows[2];    // 0 the heal, 1 the horse call
        static uint32_t numbers[2] = {};
        static const da::Action kActions[2] = {da::Action::Heal, da::Action::HorseCall};
        static const intents::Intent kIntentsOf[2] = {intents::Intent::Heal, intents::Intent::HorseCall};
        static const char* const kDirName[5] = {"none", "up", "down", "left", "right"};
        const uint64_t dpadNow = GetTickCount64();
        const bool inPlay = gameplay && !menu.blockPad && !gameMenuUp && !inGame.shown &&
                            !CutsceneDetected();
        if (shift.dpad != was) {
            routed = false;
            if (shift.dpad != Dpad::None) {
                const int dir = static_cast<int>(shift.dpad) - 1;  // 0 up, 1 down, 2 left, 3 right
                const intents::Intent it = intents::DpadIntent(dir);
                char source[160];
                std::snprintf(source, sizeof(source),
                              "the right stick click held with the left stick pushed %s (D-pad %s)",
                              kDirName[dir + 1], kDirName[dir + 1]);
                intentlayer::Begin(it, source);
                const int k = it == intents::Intent::Heal ? 0 : it == intents::Intent::HorseCall ? 1 : -1;
                if (k >= 0 &&
                    intents::AskFirst(it, intentlayer::Current().intents, da::On(kActions[k]), inPlay) &&
                    !flows[k].busy() && flows[k].Start(true, dpadNow, 150)) {
                    numbers[k] = da::Box().Post(kActions[k]);
                    routed = true;
                    intentlayer::Step(it, k == 0 ? "asked of the game by key (heal_direct)"
                                                 : "asked of the game by key (horse_call_direct)");
                } else {
                    char why[160];
                    std::snprintf(why, sizeof(why), "D-pad %s held in the game's pad while the stick is pushed%s",
                                  kDirName[dir + 1],
                                  k < 0 ? "" : !inPlay ? " (not in play: a menu or a scene)" : " (its ask is off)");
                    intentlayer::End(it, intents::Result::Pressed, why);
                }
            }
            was = shift.dpad;
        }
        bool fallback[2] = {};
        for (int k = 0; k < 2; ++k) {
            if (!flows[k].busy()) continue;
            const da::Answer answer =
                flows[k].asking() ? da::Box().Take(kActions[k], numbers[k]) : da::Answer::None;
            fallback[k] = flows[k].Update(dpadNow, answer);
            const da::Event event = flows[k].event();
            const char* button = k == 0 ? "D-pad down" : "D-pad left";
            if (event == da::Event::Took) {
                intentlayer::End(kIntentsOf[k], intents::Result::Took, "the game took it by key: no D-pad press");
            } else if (event == da::Event::FellBack || event == da::Event::TimedOut) {
                char detail[160];
                std::snprintf(detail, sizeof(detail), "%s: %s pressed instead",
                              event == da::Event::TimedOut ? "no answer in 300 ms"
                                                           : da::AnswerName(flows[k].fallbackAnswer()),
                              button);
                intentlayer::End(kIntentsOf[k], intents::Result::FellBack, detail);
            }
        }
        pad.dpadUp = shift.dpad == Dpad::Up;
        pad.dpadDown = (shift.dpad == Dpad::Down && !routed) || fallback[0];
        pad.dpadLeft = (shift.dpad == Dpad::Left && !routed) || fallback[1];
        pad.dpadRight = shift.dpad == Dpad::Right;
    }
    if (pad.dpadRight) {
        g_stowTick.store(GetTickCount64(), std::memory_order_relaxed);
    }
    // The sword (see SwordButtons.h). Last, so nothing above can draw it.
    SwordState sword;
    {
        std::lock_guard lock(g_swordMutex);
        if (g_swordTick != 0 && GetTickCount64() - g_swordTick <= 200) {
            sword = g_sword;
        }
    }
    // The game's time stopped in play: a tutorial's prompt waits for a button (FreezePrompt.h,
    // docs/FLASHBACK.md). Its buttons are its own then, and a swing is its attack.
    static freeze::Prompt freezePrompt;
    // Not the VR menu's own pause (InGameMenuGame.cpp): its time stop is no tutorial's.
    const freeze::Output frozen = FreezeUpdate(freezePrompt, gameplay && !inGame.shown && !inGame.holdPad);
    g_promptFrozen.store(frozen.frozen, std::memory_order_relaxed);
    if (frozen.frozen) {
        sword = SwordState{};  // not known: SwordButtons and KeepLeftTrigger leave the pad be
        pad.x = pad.x || frozen.pressX;
        // Bout 175: "Target the pulsing enemy and attack" waits for X with the left stick at
        // that enemy, seen only from the game's camera, not in VR. A swing aims the stick round
        // the compass, the next eighth each swing (forward first), so a
        // few swings find him.
        // The stick is held at the aim the whole freeze (the game reads it before the X), and
        // 0.4 s after a swing that did not end the freeze the aim moves to the next eighth.
        static int aimStep = 0;
        static uint64_t advanceAt = 0;
        static const int kOrder[8] = {0, 1, 7, 2, 6, 3, 5, 4};  // forward, then out
        const uint64_t aimNow = GetTickCount64();
        if (frozen.pressX) {
            advanceAt = aimNow + 400;
            Log("freeze: the swing's attack aimed %.0f deg from the game camera's forward "
                "(swing %d)", static_cast<float>(kOrder[aimStep % 8]) * 45.0f, aimStep + 1);
        }
        if (advanceAt != 0 && aimNow >= advanceAt) {
            advanceAt = 0;
            ++aimStep;
        }
        const float angle = static_cast<float>(kOrder[aimStep % 8]) * 0.78539816f;
        pad.leftStickX = std::sin(angle);
        pad.leftStickY = std::cos(angle);
    }
    static SwordButtons swordButtons;
    static SwordState lastSword;
    const bool yAsked = pad.y;
    if (sword.known) {
        // The face buttons' gate (SwordButtons.h, vr_input.txt xy_keep): in play the player's X
        // and Y are no attacks of the game's; Y still takes a prompt the game shows and the horse.
        sword.xyKeep = intentlayer::Current().xyKeep;
        sword.inPlay = gameplay && !menu.blockPad && !inGame.shown && !inGame.gameMenuScreen &&
                       !gameMenuUp && !CutsceneDetected();
        const uint64_t rideAt = g_rideTick.load(std::memory_order_acquire);
        sword.riding = rideAt != 0 && GetTickCount64() - rideAt <= 200;
        handinteract::Scene promptScene;
        sword.promptKnown = handinteract::Hooked() && handinteract::LatestScene(&promptScene, 300);
        sword.promptUp = sword.promptKnown && handinteract::Current(promptScene) >= 0;
    }
    swordButtons.Update(sword, &pad, GetTickCount64());
    if (swordButtons.TakeDoublePress()) {
        Log("input: X or Y pressed twice with the sword put away: it reaches the game (its own "
            "draw from the pad, the escape)");
    }
    for (int face = 0; face < 2; ++face) {
        // One line per press of the player's X or Y in play: kept, or why it went (xy_keep).
        if (!swordButtons.Rose(face) || !sword.known || !sword.xyKeep || !sword.inPlay) continue;
        if (swordButtons.Kept(face) != FaceKept::None) {
            Log("input: the player's %s kept from the game: %s", face == 0 ? "X" : "Y",
                FaceKeptText(swordButtons.Kept(face)));
        } else if (const char* why = swordButtons.YWhy(); face == 1 && why) {
            Log("input: the player's Y to the game: %s", why);
        }
    }
    // A blade in his hand: LT is only the wipe's pinch, never the game's (bout 167).
    const bool ltKept = KeepLeftTrigger(sword, &pad);
    KeepPinchTrigger(sword, &pad);  // the pinched tanto's trigger (DualWield.h)
    sources.Note("the sword's buttons (its draw press)", pad);
    standoff::NoteY(yAsked, pad.y, sword.stored, sword.moving);  // log only (standoff_probe.txt)
    if (sword.known && lastSword.known) {
        if (sword.scabbard && !lastSword.scabbard) {
            PulseHand(0, 0.6f, 40000000);
        }
        if (sword.handle && !lastSword.handle) {
            PulseHand(1, 0.6f, 40000000);
        }
        if (sword.moving && !lastSword.moving) {
            PulseHand(sword.scabbard ? 0 : 1, 1.0f, 70000000);  // the hilt starts to move
        }
        if (lastSword.moving && !sword.moving) {
            PulseHand(1, 1.0f, 100000000);  // out, or put away
        }
    }
    lastSword = sword;
    PlayBow(&pad, right.x, right.y, grips);
    g_ltToGameTick.store(pad.leftTrigger > 0.3f ? GetTickCount64() : 0, std::memory_order_relaxed);
    sources.Note("the bow (bow_grips.txt)", pad);
    // The map scroll (map_scroll.txt) before the gadgets: its grip is no one else's.
    const bool scrollGrip = PlayMapScroll(&pad, grips, sword);
    const int scrollSide =  // the hand the scroll has, or none
        scrollGrip ? mapscroll::TakingHand(static_cast<mapscroll::Mode>(g_mapScrollMode.load(std::memory_order_relaxed)))
                   : -1;
    sources.Note("the map scroll", pad);
    // The focus grip (map_scroll.txt focus_grip, FocusGrip.h): a free hand's grip at either ear,
    // after the bow (which takes a left grip at its spot by the left side of the head first).
    bool focusKeep[2] = {};
    {
        const bool focusGrips[2] = {grips[0] && scrollSide != 0, grips[1] && scrollSide != 1};
        const bool focusInPlay = gameplay && !menu.blockPad && !menu.blockHands && !gameMenuUp &&
                                 !inGame.shown && !CutsceneDetected();
        PlayFocusGrip(&pad, focusGrips, sword, focusInPlay, focusKeep);
    }
    sources.Note("the focus grip", pad);
    bool gadgetGrips[2] = {grips[0] && scrollSide != 0 && !focusKeep[0],
                           grips[1] && scrollSide != 1 && !focusKeep[1]};
    {
        // The gesture guard (GestureGuard.h): a grip that closes during the clap or a seal (or just
        // after), or with both hands free fists, takes no belt gadget until it opens. A gadget
        // already in the hand is never let go by it.
        static bool latched[2] = {};
        const uint64_t guardNow = GetTickCount64();
        for (int side = 0; side < 2; ++side) {
            if (!gadgetGrips[side]) {
                latched[side] = false;
                continue;
            }
            if (latched[side]) {
                gadgetGrips[side] = false;
                continue;
            }
            if (g_gadgetHeld[side].load(std::memory_order_relaxed) != static_cast<int>(torsogadgets::Item::None)) {
                continue;
            }
            const gestureguard::Owner by = GuardOwner(gestureguard::Gesture::Gadget, side, guardNow);
            if (by != gestureguard::Owner::Count) {
                latched[side] = true;
                gadgetGrips[side] = false;
                GuardReport(gestureguard::Gesture::Gadget, by, side, guardNow,
                            side == 0 ? "the left grip takes no belt gadget until it opens"
                                      : "the right grip takes no belt gadget until it opens");
            }
        }
    }
    PlayGadgets(&pad, gadgetGrips, sword);  // after the sword and the bow, which come first
    sources.Note("the gadgets", pad);
    DropKageSmoke(&pad);  // Kage-Kubi's smoke bomb, after the gadgets' own throws
    sources.Note("Kage-Kubi's smoke", pad);
    PlayHorseCall(&pad);
    sources.Note("the horse call", pad);
    // hand_interact.txt (HandInteract.h): a hand at the game's current interact presses Y.
    PlayInteract(&pad, grips, sword, menu.blockHands || menu.blockPad || !gameplay);
    sources.Note("the hand interacts", pad);
    PressReinButton(&pad);  // ReinMount.h: getting on or off with the reins
    sources.Note("the reins' button", pad);
    // auto_interact.txt (AutoInteract.h): his horse, squeeze-throughs, crawlspaces taken by
    // walking or jumping into them.
    // The right trigger in the air with a blade in the hand is the air dash's (AirDash.h), from
    // there until it is let go: never an interaction's, nor the game's RT.
    static airdash::KeepTrigger airTrigger;
    static bool airKept = false;
    const bool airKeeps = airTrigger.Update(
        ownTrigger[1] > 0.1f,
        airdash::Fresh(airdash::Live().bladeAt.load(std::memory_order_relaxed), GetTickCount64()));
    if (airKeeps) pad.rightTrigger = 0.0f;
    if (airKeeps != airKept) {
        airKept = airKeeps;
        Log("input: the right trigger %s", airKeeps ? "is the air dash's until it is let go: kept from the game"
                                                    : "is the game's again (let go after the air)");
    }
    // Held with both hands on a katana-class blade it is the two-hand finisher's (KatanaFinish.h), from
    // there until it is let go: never an interaction's, nor the game's RT.
    static airdash::KeepTrigger finishTrigger;
    static bool finishKept = false;
    const bool finishKeeps = finishTrigger.Update(
        ownTrigger[1] > 0.1f,
        airdash::Fresh(katanafinish::Live().readyAt.load(std::memory_order_relaxed), GetTickCount64()));
    if (finishKeeps) pad.rightTrigger = 0.0f;
    if (finishKeeps != finishKept) {
        finishKept = finishKeeps;
        Log("input: the right trigger %s", finishKeeps ? "with both hands on the blade is the finisher's until it is "
                                                         "let go: kept from the game"
                                                       : "is the game's again (the finisher's let go)");
    }
    PlayAutoInteract(&pad, sword, menu.blockHands || menu.blockPad || !gameplay,
                     airKeeps || finishKeeps ? 0.0f : ownTrigger[1], ownGrip[1]);
    sources.Note("the auto interactions", pad);
    // walkup.txt (game/Walkup.h): while the bamboo strike runs, real cuts are its strikes (the
    // game's own reads answered) and the mod's other buttons stay off its five.
    PlayBamboo(&pad, sword, ownTrigger[1]);
    sources.Note("the bamboo strike", pad);
    // arm_sprint.txt (ArmSprint.h): running arms walk, run and sprint Jin; never in a menu, a
    // tutorial's freeze or with the left stick as the D-pad.
    PlayArmSprint(&pad, sword,
                  menu.blockHands || menu.blockPad || !gameplay || frozen.frozen ||
                      shift.blockMove);
    // Last: with a blade in his hand nothing above brings the bow out with LT either.
    const bool ltKeptLate = KeepLeftTrigger(sword, &pad);
    KeepPinchTrigger(sword, &pad);
    {
        static uint64_t keptLogged = 0;
        const uint64_t keptNow = GetTickCount64();
        if ((ltKept || ltKeptLate) && keptNow - keptLogged >= 1000) {
            keptLogged = keptNow;
            Log("input: LT kept from the game: a blade in his hand (%s), the trigger is only "
                "the wipe's pinch%s",
                sword.tanto ? "the tanto" : "the katana",
                ltKeptLate ? "; something of the mod's had put it down after the sword: "
                             "taken off too" : "");
        }
    }
    BuzzHands();  // after the sword's pulses, which keep it waiting
    // The double jump (jump.txt, game/BigJump.h): a press of A in the air in a jump is the mod's,
    // not the game's (bout of 14:31:06: the game's ledge grab took his body instead).
    pad.a = bigjump::XrA(pad.a);
    if (menu.blockPad) {  // the VR menu is open: a neutral pad, but the menu button
        const bool start = pad.start;
        pad = input::GamepadState{};
        pad.start = start;
    }
    if (inGame.gameMenuScreen && !inGame.shown) {
        // A game menu screen is up (bout 251: the Skills tab could not be left): the player's own
        // buttons and sticks reach it, past the mod's blocks (the sword's, the fists', the reins').
        const XrVector2f menuLeft = VectorState(g_stickAction, g_handPaths[0]);
        const XrVector2f menuRight = VectorState(g_stickAction, g_handPaths[1]);
        pad.a = rawA;
        pad.b = rawB;
        pad.x = rawX;
        pad.y = rawY;
        // Not a grip that holds the map scroll or the focus (it closed in play, kept from LB then):
        // let into the menu it would be a new LB, a tab to the left, and it would hold LB down
        // under the map's own LB steps (MapScroll.h MapOpener).
        pad.leftShoulder = rawShoulder[0] && !scrollGrip && !focusKeep[0];
        pad.rightShoulder = rawShoulder[1] && !focusKeep[1];
        pad.leftTrigger = rawTrigger[0];
        pad.rightTrigger = rawTrigger[1];
        pad.leftThumb = rawL3;
        pad.leftStickX = menuLeft.x;
        pad.leftStickY = menuLeft.y;
        pad.rightStickX = menuRight.x;
        pad.rightStickY = menuRight.y;
        static uint64_t menuLogged = 0;
        const uint64_t menuNow = GetTickCount64();
        if ((rawA || rawB) && menuNow - menuLogged >= 1000) {
            menuLogged = menuNow;
            Log("game menu: the player's %s straight to the game", rawB ? "B" : "A");
        }
    }
    // The pad's intents (the intent layer): each raw press of A, B, X, Y, Menu and the left stick
    // click is one intent, ended by what reached the game's pad within 150 ms (the chord holds a
    // click back up to 50 ms). None of them has a request of the game's yet: their button.
    {
        struct PadIntent {
            int slot;
            intents::Intent intent;
            const char* button;
        };
        static const PadIntent kPad[] = {
            {kRawA, intents::Intent::Jump, "A"},       {kRawB, intents::Intent::Dodge, "B"},
            {kRawX, intents::Intent::Attack, "X"},     {kRawY, intents::Intent::Heavy, "Y"},
            {kRawMenu, intents::Intent::Menu, "Start"}, {kRawL3, intents::Intent::Run, "L3"},
        };
        constexpr int kPadIntents = static_cast<int>(sizeof(kPad) / sizeof(kPad[0]));
        static uint64_t since[kPadIntents] = {};
        const uint64_t padNow = GetTickCount64();
        const bool bits[kPadIntents] = {pad.a, pad.b, pad.x, pad.y, pad.start, pad.leftThumb};
        for (int i = 0; i < kPadIntents; ++i) {
            const PadIntent& p = kPad[i];
            if (g_rawRose[p.slot]) {
                char source[160];
                std::snprintf(source, sizeof(source), "%s (%s)", kRawSlots_[p.slot].name,
                              kRawSlots_[p.slot].path);
                intentlayer::Begin(p.intent, source);
                since[i] = padNow;
            }
            if (since[i] == 0) continue;
            if (bits[i]) {
                char detail[96];
                std::snprintf(detail, sizeof(detail), "%s to the game's pad", p.button);
                intentlayer::End(p.intent, intents::Result::Pressed, detail);
                since[i] = 0;
            } else if (padNow - since[i] >= 150) {
                const char* why =
                    p.intent == intents::Intent::Run && chordTick != 0 && padNow - chordTick <= 300
                        ? "both stick clicks: the debug panel's"
                    : menu.blockPad || inGame.shown ? "a menu has the pad (the VR menu)"
                    : frozen.frozen                 ? "a tutorial's prompt has the buttons"
                    : p.intent == intents::Intent::Menu
                        ? "the in-game VR menu's button (menu_button.txt)"
                    : (p.intent == intents::Intent::Attack || p.intent == intents::Intent::Heavy) &&
                              swordButtons.Kept(p.intent == intents::Intent::Attack ? 0 : 1) !=
                                  FaceKept::None
                        ? FaceKeptText(swordButtons.Kept(p.intent == intents::Intent::Attack ? 0 : 1))
                        : "the mod's own use of it (the sword's buttons, the fists, the reins, the "
                          "horse, a gesture)";
                intentlayer::End(p.intent, intents::Result::Kept, why);
                since[i] = 0;
            }
        }
    }
    input::NoteSources(sources.lt(), sources.lb());
    input::Update(pad);
    {
        // The intent layer's clock: intents open too long end, and every 10 s the summary with the
        // raw OpenXR presses of the same window.
        static uint64_t lastSummary = 0;
        const uint64_t tickNow = GetTickCount64();
        if (lastSummary == 0) lastSummary = tickNow;
        const bool due = tickNow - lastSummary >= intents::kSummaryMs;
        std::string raw;
        if (due) {
            lastSummary = tickNow;
            raw = g_rawEdges.Window([](int k) { return k < kRawSlots ? kRawSlots_[k].name : "?"; });
        }
        intentlayer::Tick(tickNow, due ? raw.c_str() : nullptr);
    }

    static uint64_t lastPoseLog = 0;
    const uint64_t now = GetTickCount64();
    const bool logPose = now - lastPoseLog >= 1000;
    if (logPose) {
        lastPoseLog = now;
    }
    for (int hand = 0; hand < 2; ++hand) {
        if (g_handSpace[hand] == XR_NULL_HANDLE) {
            continue;
        }
        XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
        const XrResult result = xrLocateSpace(g_handSpace[hand], g_space, time, &location);
        const bool valid = XR_SUCCEEDED(result) &&
                           (location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
                           (location.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
        g_handPoseValid[hand].store(valid, std::memory_order_relaxed);
        if (valid) {
            g_handPoseTick[hand].store(GetTickCount64(), std::memory_order_relaxed);
        }
        if (!valid) {
            continue;
        }
        g_handPoseEver[hand] = true;
        // The pointing ray in the grip's axes (the force pull's aim, roll-invariant: bout 232).
        if (g_aimSpace[hand] != XR_NULL_HANDLE) {
            XrSpaceLocation aim{XR_TYPE_SPACE_LOCATION};
            if (XR_SUCCEEDED(xrLocateSpace(g_aimSpace[hand], g_handSpace[hand], time, &aim)) &&
                (aim.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
                const float x = aim.pose.orientation.x, y = aim.pose.orientation.y,
                            z = aim.pose.orientation.z, w = aim.pose.orientation.w;
                const float ray[3] = {-2.0f * (x * z + w * y), -2.0f * (y * z - w * x),
                                      -(1.0f - 2.0f * (x * x + y * y))};
                const float n = std::sqrt(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]);
                if (std::isfinite(n) && n > 0.5f) {
                    for (int k = 0; k < 3; ++k) {
                        g_aimInGrip[hand][k].store(ray[k] / n, std::memory_order_relaxed);
                    }
                    const bool first = !g_aimInGripKnown[hand].exchange(true, std::memory_order_relaxed);
                    if (first) {
                        // Its angle from the grip's -Y (the fingers' way the pull used before).
                        const float off = std::acos(std::fmax(-1.0f, std::fmin(1.0f, -ray[1] / n))) *
                                          57.2957795f;
                        Log("aim: the %s controller's pointing ray, in its grip's axes (%.2f %.2f "
                            "%.2f): %.0f deg from the grip's fingers' way (-Y); the force pull aims "
                            "along it (roll-invariant)",
                            hand == 0 ? "left" : "right", ray[0] / n, ray[1] / n, ray[2] / n, off);
                    }
                }
            }
        }
        const float raw[3] = {location.pose.position.x, location.pose.position.y,
                              location.pose.position.z};
        // reach.txt: each hand is moved toward or away from the head by the player's scale, so
        // Jin's hands are where the player's are on the player's own body (AutoCalibrate.h).
        // Everything that uses the hands (his arms, the sword, the bow, the gadgets) follows.
        float scaled[3] = {raw[0], raw[1], raw[2]};
        const float reach = g_reachScale.load(std::memory_order_relaxed);
        if (reach != 1.0f && g_headPoseValid.load(std::memory_order_relaxed)) {
            const float head[3] = {g_headPosition[0].load(std::memory_order_relaxed),
                                   g_headPosition[1].load(std::memory_order_relaxed),
                                   g_headPosition[2].load(std::memory_order_relaxed)};
            autocal::ApplyReach(head, raw, reach, scaled);
        }
        float turn[4] = {location.pose.orientation.x, location.pose.orientation.y,
                         location.pose.orientation.z, location.pose.orientation.w};
        for (int i = 0; i < 4; ++i) {
            g_handRawQ[hand][i].store(turn[i], std::memory_order_relaxed);  // before any blend
        }
        if (g_signPalmsOut.active) {
            // The seal stance's palm (game/SignPose.h): its baseline, tipped by its sign's step.
            float held[4];
            if (signpose::Palm(g_handSigns.base(hand), turn, g_signPalmsOut.shown[hand],
                               g_signPalmsOut.hold[hand], held)) {
                std::memcpy(turn, held, sizeof(turn));
            }
        }
        if (g_prayerShare > 0.0f && g_headPoseValid.load(std::memory_order_relaxed)) {
            // The VR menu's prayer pose: Jin's hands, not the controllers (g_handRaw).
            const float head[3] = {g_headPosition[0].load(std::memory_order_relaxed),
                                   g_headPosition[1].load(std::memory_order_relaxed),
                                   g_headPosition[2].load(std::memory_order_relaxed)};
            ApplyPrayerPose(hand, head, reach, scaled, turn);
        }
        for (int i = 0; i < 3; ++i) {
            g_handRaw[hand][i].store(raw[i], std::memory_order_relaxed);
            g_handPosition[hand][i].store(scaled[i], std::memory_order_relaxed);
        }
        g_handOrientation[hand][0].store(turn[0], std::memory_order_relaxed);
        g_handOrientation[hand][1].store(turn[1], std::memory_order_relaxed);
        g_handOrientation[hand][2].store(turn[2], std::memory_order_relaxed);
        g_handOrientation[hand][3].store(turn[3], std::memory_order_relaxed);
        if (logPose) {
            Log("xr: hand %d pose=(%.3f,%.3f,%.3f) q=(%.3f,%.3f,%.3f,%.3f)", hand,
                location.pose.position.x, location.pose.position.y,
                location.pose.position.z, location.pose.orientation.x,
                location.pose.orientation.y, location.pose.orientation.z,
                location.pose.orientation.w);
        }
    }

    float handPosition[3]{};
    float handOrientation[4]{};
    const float rightTrigger = FloatState(g_triggerAction, g_handPaths[1]);
    // The old draw-and-release scaffold; with vr_bow.txt, PlayBow has the bow instead.
    if (g_vrBowOn.load(std::memory_order_relaxed)) {
        g_bowHeld = false;
        g_bowMaxDraw = 0.0f;
    } else if (rightTrigger > 0.5f && HandPose(0, handPosition, handOrientation) &&
        HandPose(1, handPosition, handOrientation)) {
        float bowPosition[3]{};
        float bowOrientation[4]{};
        float stringPosition[3]{};
        float stringOrientation[4]{};
        if (HandPose(0, bowPosition, bowOrientation) &&
            HandPose(1, stringPosition, stringOrientation)) {
            const float dx = stringPosition[0] - bowPosition[0];
            const float dy = stringPosition[1] - bowPosition[1];
            const float dz = stringPosition[2] - bowPosition[2];
            const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            const float draw = std::max(0.0f, std::min(1.0f, (distance - 0.2f) / 0.4f));
            g_bowMaxDraw = std::max(g_bowMaxDraw, draw);
            g_bowHeld = true;
        }
    } else if (g_bowHeld) {
        if (g_bowMaxDraw > 0.15f) {
            const float speed = bow::LaunchSpeed(g_bowMaxDraw);
            Log("bow: release draw=%.2f speed=%.2f m/s", g_bowMaxDraw, speed);
            training::Note(training::Skill::BowRelease);
            PulseHand(0, 0.4f, 30000000);
            PulseHand(1, 0.6f, 40000000);
            if (TrainingMode()) {
                const int count = g_trainingBow.fetch_add(1) + 1;
                g_trainingBowDone = true;
                Log("training: bow releases=%d", count);
                UpdateTrainingChecklist();
            }
        }
        g_bowHeld = false;
        g_bowMaxDraw = 0.0f;
    }

    UpdateTrainingChecklist();

    static uint64_t lastWake = 0;    const uint64_t nowWake = GetTickCount64();
    if (nowWake - lastWake >= 2000 &&
        (!g_handPoseValid[0].load(std::memory_order_relaxed) ||
         !g_handPoseValid[1].load(std::memory_order_relaxed))) {
        lastWake = nowWake;
        XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
        vibration.duration = 50000000;
        vibration.frequency = XR_FREQUENCY_UNSPECIFIED;
        vibration.amplitude = 0.4f;
        for (int hand = 0; hand < 2; ++hand) {
            XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};
            info.action = g_hapticAction;
            info.subactionPath = g_handPaths[hand];
            const XrResult result = xrApplyHapticFeedback(
                g_session, &info, reinterpret_cast<const XrHapticBaseHeader*>(&vibration));
            Log("xr: haptic wake hand=%d result=%d", hand, static_cast<int>(result));
        }
    }
}

// The blit's root signature and SRV heap, while the session is set up. No shaders: the
// pipeline is made later (CreateBlitPso, MakePipelines).
bool CreateBlitRoot() {
    // The shaders: shaders/xr_blit.hlsl and xr_blit_debug.hlsl (render/ShaderSet.h).

    HRESULT hr = S_OK;

    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    range.RegisterSpace = 0;
    range.OffsetInDescriptorsFromTableStart = 0;

    D3D12_ROOT_PARAMETER parameter[3]{};
    parameter[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter[0].DescriptorTable.NumDescriptorRanges = 1;
    parameter[0].DescriptorTable.pDescriptorRanges = &range;
    parameter[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[1].Constants.ShaderRegister = 1;
    parameter[1].Constants.Num32BitValues = 45;
    parameter[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[2].Constants.ShaderRegister = 2;
    parameter[2].Constants.Num32BitValues = 16;
    parameter[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderRegister = 0;
    sampler.RegisterSpace = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;

    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 3;
    rootDesc.pParameters = parameter;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ID3DBlob* signature = nullptr;
    ID3DBlob* rootError = nullptr;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature,
                                     &rootError);
    if (FAILED(hr)) {
        Log("xr: root signature serialize failed: %s",
            rootError ? static_cast<const char*>(rootError->GetBufferPointer()) : "?");
        if (rootError) rootError->Release();
        return false;
    }
    if (FAILED(g_device->CreateRootSignature(0, signature->GetBufferPointer(),
                                             signature->GetBufferSize(),
                                             IID_PPV_ARGS(&g_rootSignature)))) {
        Log("xr: root signature creation failed");
        signature->Release();
        return false;
    }
    signature->Release();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    // The images, then the UI target from before and from after the UI pass
    // (render/HudSplit.h, capture::Acquire).
    heapDesc.NumDescriptors = 3 * capture::kSlots;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(g_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_srvHeap)))) {
        Log("xr: SRV heap creation failed");
        return false;
    }
    g_srvSize = g_device->GetDescriptorHandleIncrementSize(
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    Log("xr: blit root signature and SRV heap ready (RTV format=%d); its pipeline is made "
        "after the headset's first frames",
        static_cast<int>(g_swapchainFormat));
    return true;
}

// The blit's pipeline with the shaders `name`: xr_blit (the game's image, for play) or
// xr_blit_debug (with the debug lines, debug_overlay.txt). Both use g_rootSignature. Made by
// MakePipelines, after the headset's first frames.
bool CreateBlitPso(const char* name, ID3D12PipelineState** out) {
    if (!g_rootSignature) {
        return false;
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_rootSignature;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = g_swapchainFormat;
    pso.SampleDesc = {1, 0};
    pso.NodeMask = 0;
    shaders::Kind kind = shaders::Kind::Dxil;
    const HRESULT hr = shaders::CreatePipeline(g_device, pso, name, out, &kind);
    if (FAILED(hr)) {
        Log("xr: %s PSO creation failed (0x%08X)", name, static_cast<unsigned>(hr));
        return false;
    }
    Log("xr: %s pipeline ready (RTV format=%d, shaders %s%s)", name,
        static_cast<int>(g_swapchainFormat), shaders::KindName(kind),
        shaders::PreferDxbc() ? ", dxbc_shaders.txt" : "");
    return true;
}

bool CreatePanelPipeline() {
    // The shaders: shaders/xr_panel.hlsl (render/ShaderSet.h).

    HRESULT hr = S_OK;

    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    range.OffsetInDescriptorsFromTableStart = 0;

    // The pixel shader reads the ray matrix (b0). It used to read b1, which the root
    // signature gave only to the vertex shader, as one constant: CreateGraphicsPipelineState
    // refused that with E_INVALIDARG ("xr: panel PSO failed (0x80070057)" in every log).
    D3D12_ROOT_PARAMETER parameters[3]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    parameters[0].Descriptor.ShaderRegister = 0;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable.NumDescriptorRanges = 1;
    parameters[1].DescriptorTable.pDescriptorRanges = &range;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[2].Constants.ShaderRegister = 1;
    parameters[2].Constants.Num32BitValues = 1;
    parameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderRegister = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;

    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 3;
    rootDesc.pParameters = parameters;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    ID3DBlob* signature = nullptr;
    ID3DBlob* rootError = nullptr;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature,
                                     &rootError);
    if (FAILED(hr)) {
        Log("xr: panel root signature failed: %s",
            rootError ? static_cast<const char*>(rootError->GetBufferPointer()) : "?");
        if (rootError) rootError->Release();
        return false;
    }
    if (FAILED(g_device->CreateRootSignature(0, signature->GetBufferPointer(),
                                             signature->GetBufferSize(),
                                             IID_PPV_ARGS(&g_panelRoot)))) {
        signature->Release();
        return false;
    }
    signature->Release();

    D3D12_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_panelRoot;
    pso.InputLayout = {nullptr, 0};
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = g_swapchainFormat;
    pso.SampleDesc = {1, 0};
    shaders::Kind kind = shaders::Kind::Dxil;
    hr = shaders::CreatePipeline(g_device, pso, "xr_panel", &g_panelPso, &kind);
    if (FAILED(hr)) {
        Log("xr: panel PSO failed (0x%08X)", static_cast<unsigned>(hr));
        return false;
    }

    struct PanelVertex {
        float position[3];
        float uv[2];
    };
    const PanelVertex vertices[4] = {
        {{-0.5f, -0.5f, 0.0f}, {0.0f, 1.0f}},
        {{0.5f, -0.5f, 0.0f}, {1.0f, 1.0f}},
        {{0.5f, 0.5f, 0.0f}, {1.0f, 0.0f}},
        {{-0.5f, 0.5f, 0.0f}, {0.0f, 0.0f}},
    };
    const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};

    const auto createUpload = [](UINT64 size, ID3D12Resource** resource) {
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = size;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc = {1, 0};
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_UPLOAD;
        return g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                 D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 IID_PPV_ARGS(resource));
    };

    if (FAILED(createUpload(sizeof(vertices), &g_panelVertexBuffer)) ||
        FAILED(createUpload(sizeof(indices), &g_panelIndexBuffer)) ||
        FAILED(createUpload(64, &g_panelConstantBuffer))) {
        Log("xr: panel buffers failed");
        return false;
    }
    void* mapped = nullptr;
    if (FAILED(g_panelVertexBuffer->Map(0, nullptr, &mapped))) {
        return false;
    }
    std::memcpy(mapped, vertices, sizeof(vertices));
    g_panelVertexBuffer->Unmap(0, nullptr);
    if (FAILED(g_panelIndexBuffer->Map(0, nullptr, &mapped))) {
        return false;
    }
    std::memcpy(mapped, indices, sizeof(indices));
    g_panelIndexBuffer->Unmap(0, nullptr);
    if (FAILED(g_panelConstantBuffer->Map(0, nullptr, &g_panelConstantMapped))) {
        return false;
    }

    g_panelVertexView.BufferLocation = g_panelVertexBuffer->GetGPUVirtualAddress();
    g_panelVertexView.SizeInBytes = sizeof(vertices);
    g_panelVertexView.StrideInBytes = sizeof(PanelVertex);
    g_panelIndexView.BufferLocation = g_panelIndexBuffer->GetGPUVirtualAddress();
    g_panelIndexView.SizeInBytes = sizeof(indices);
    g_panelIndexView.Format = DXGI_FORMAT_R16_UINT;
    Log("xr: panel pipeline ready (world-space menu, shaders %s)", shaders::KindName(kind));
    return true;
}

bool PanelMode() {
    // The virtual screen is now an OpenXR quad layer; the game image must fill
    // the whole swapchain so the quad has no inset borders.
    return false;
}

bool CutsceneMode() {
    const float fov = patterns::CurrentFov();
    const uint64_t fovTick = patterns::CurrentFovTick();
    const bool fovFresh = fovTick != 0 && GetTickCount64() - fovTick <= 1000;
    return xr::CutsceneDetected() || (fovFresh && fov > 0.01f && fov < 0.75f);
}

// Diagnostic: proj_test.txt fills the projection layer with solid per-eye
// colours and skips the game blit, so "full field" vs "rectangle" is
// unambiguous in the headset.
bool ProjectionTest() {
    static uint64_t lastCheck = 0;
    static bool mode = false;
    const uint64_t now = GetTickCount64();
    if (now - lastCheck >= 1000) {
        lastCheck = now;
        mode = switches::SwitchOn(g_exeDir, L"proj_test.txt");
    }
    return mode;
}

// Diagnostic: proj_slice1.txt submits array slice 1 to both eyes with real
// per-eye poses. If both eyes then show the same image, slice 0 is the problem;
// if the left stays black, the runtime's left-eye path is at fault.
bool ProjectionSliceOne() {
    static uint64_t lastCheck = 0;
    static bool mode = false;
    const uint64_t now = GetTickCount64();
    if (now - lastCheck >= 1000) {
        lastCheck = now;
        mode = switches::SwitchOn(g_exeDir, L"proj_slice1.txt");
    }
    return mode;
}

bool DebugOverlay() {    static uint64_t lastCheck = 0;
    static bool mode = false;
    const uint64_t now = GetTickCount64();
    if (now - lastCheck >= 1000) {
        lastCheck = now;
        mode = switches::SwitchOn(g_exeDir, L"debug_overlay.txt");
    }
    return mode;
}

bool TrainingMode() {
    static uint64_t lastCheck = 0;
    static bool mode = false;
    const uint64_t now = GetTickCount64();
    if (now - lastCheck >= 1000) {
        lastCheck = now;
        const std::wstring path = g_exeDir + L"training_mode.txt";
        const bool next = switches::SwitchOnAt(path);
        if (next != mode) {
            mode = next;
            if (mode) {
                Log("training: ON - swing right controller across the magenta target; "
                    "hold right trigger, pull hands apart, release for the bow");
            } else {
                Log("training: OFF");
            }
        }
    }
    return mode;
}

// --- The mod's pipelines, one at a time ----------------------------------------------------
//
// None is made while the OpenXR session is set up: that is where a tester's NVIDIA driver
// (617.42, RTX 5070 Ti) crashed in its shader compiler three times (2026-12-03), and where
// the driver, the runtime and overlay programs make theirs. On the XR thread instead:
// - the blit, the only one that is needed, after the headset's first 3 frames;
// - then the overlays, one by one: the calibration prompt's panel 3 s after the game's image
//   first reached the headset (the prompt waits for it), the scabbard's highlight 3 s later,
//   then the sparks, the torso gadgets' meshes, and the HUD's quads (the floating UI, or
//   hud.txt) last, 3 s apart. Each can be left out (crash::PipelineAllowed: safe mode,
//   no_calibration_panel_pipeline.txt, no_highlight_pipeline.txt, no_sparks_pipeline.txt,
//   no_gadget_meshes_pipeline.txt, no_hud_pipeline.txt);
// - the comfort vignette after them, only when comfort_vignette.txt or the snap's fade asks for
//   it (no_vignette_pipeline.txt);
// - the title's Legends red (title_background.txt, legends with no file) right after the
//   blit, since the title is the first thing shown (no_title_grade_pipeline.txt);
// - the debug blit when debug_overlay.txt is first there, and the panel when it is first
//   drawn (it is not, now);
// - the window's copies of the sparks and the meshes (window_sparks.txt, for recordings)
//   only after all of the headset's, on the game's thread (render/FrameCapture.cpp).
// Each is logged as it starts and ends, and named in tsushimavr_progress.txt while it is made
// and for 2 s after (a driver may compile on a thread of its own), so that a crash in the
// driver's compiler says which it was; the next start leaves that one out.
constexpr int kBlitAfterFrames = 3;
constexpr uint64_t kOverlaysAfterMs = 3000;  // after the game's image first reached the headset
constexpr uint64_t kOverlaysApartMs = 3000;
constexpr uint64_t kNamedForMs = 2000;

struct PipelineMaker {
    int frames = 0;
    bool blitTried = false;
    bool debugTried = false;
    int nextOverlay = 0;  // into kOverlays; its size when all were tried
    bool vignetteTried = false;  // made after them, and only once a comfort file asks for it
    bool sharpenTried = false;   // the same, once upscale.txt asks for sharpening
    bool titleGradeTried = false;  // right after the blit, when the Legends red is wanted
    uint64_t gameShownAt = 0;
    uint64_t lastMadeAt = 0;
    const char* named = nullptr;  // in the progress file until namedUntil
    uint64_t namedUntil = 0;
};
PipelineMaker g_maker;  // XR thread only

template <typename Make>
bool MakeNamed(const char* name, Make&& make) {
    if (g_maker.named) {
        crash::EndPipeline(g_maker.named);
    }
    const uint64_t start = GetTickCount64();
    Log("pipeline: making %s", name);
    crash::BeginPipeline(name);
    const bool made = make();
    const uint64_t end = GetTickCount64();
    Log("pipeline: %s %s (%llu ms)", name, made ? "made" : "NOT made",
        static_cast<unsigned long long>(end - start));
    g_maker.named = name;
    g_maker.namedUntil = end + kNamedForMs;
    g_maker.lastMadeAt = end;
    return made;
}

bool MakeHighlight() {
    highlight::Error error;  // the scabbard's: without it, nothing else changes
    if (highlight::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("highlight: ready (format %d)", static_cast<int>(g_swapchainFormat));
        return true;
    }
    Log("highlight: NOT available, %s failed (0x%08X)", error.step,
        static_cast<unsigned>(error.result));
    return false;
}

bool MakeSparks() {
    sparks::Error error;  // the same: only the sparks of a block need it
    if (sparks::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("sparks: ready");
        return true;
    }
    Log("sparks: NOT available, %s failed (0x%08X)", error.step,
        static_cast<unsigned>(error.result));
    return false;
}

bool MakeFlame() {
    flame::Error error;  // Chi-Homura's own fire (render/FlameMath.h): only it needs this
    if (flame::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("flame: ready (Chi-Homura's own fire)");
        return true;
    }
    Log("flame: NOT available, %s failed (0x%08X): Chi-Homura shows no fire of ours", error.step,
        static_cast<unsigned>(error.result));
    return false;
}

bool MakeBolt() {
    bolt::Error error;  // Ikazuchi's lightning (render/BoltMath.h): only its aim and its strike need it
    if (bolt::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("bolt: ready (Ikazuchi's lightning)");
        return true;
    }
    Log("bolt: NOT available, %s failed (0x%08X): Ikazuchi's bolt is not drawn (it still strikes)", error.step,
        static_cast<unsigned>(error.result));
    return false;
}

bool MakeRealm() {
    realm::Error error;  // Kanashibari's Shura realm (render/RealmMath.h): only the open realm needs it
    if (realm::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("realm: ready (Kanashibari's Shura realm: the ink, the red, the crows, leaves and smoke)");
        return true;
    }
    Log("realm: NOT available, %s failed (0x%08X): Kanashibari's realm is not drawn (the bind still works)",
        error.step, static_cast<unsigned>(error.result));
    return false;
}

bool MakePaper() {
    // Gofu's talismans (render/PaperMath.h), with the ward's letter 護 (U+8B77) drawn from the system's
    // fonts (the banners' seal face, debug/WideGlyphs.cpp); without one, the paper with its seal.
    static uint8_t mark[paper::kMark * paper::kMark];
    debugpanel::wideglyphs::Install();
    const bannerart::FaceGlyphFn letters = bannerart::FaceSource().load(std::memory_order_acquire);
    const debugpanel::WideGlyph* letter = letters ? letters(bannerart::Face::Seal, 0x8B77, 120) : nullptr;
    const bool have = bannerart::UsableGlyph(letter) && paper::FitMark(letter->alpha.data(), letter->w, letter->h, mark);
    paper::Error error;
    if (paper::Initialize(g_device, g_swapchainFormat, have ? mark : nullptr, &error)) {
        Log("paper: ready (Gofu's talismans; the letter %s)",
            have ? "drawn from the system's seal font" : "NOT there: no font has it, or none is set");
        return true;
    }
    Log("paper: NOT available, %s failed (0x%08X): Gofu's talismans are lights", error.step,
        static_cast<unsigned>(error.result));
    return false;
}

bool MakeGadgetMeshes() {
    gadgetmesh::Error error;  // the torso gadgets' meshes (torso_gadgets.txt)
    int fromGame = 0;
    if (gadgetmesh::Initialize(g_device, g_swapchainFormat, &error, g_exeDir.c_str(),
                               &fromGame)) {
        Log("gadget meshes: ready (a gourd, a kunai, a sticky and a smoke bomb); %d of them the "
            "game's own models (assets/gadget_models.bin, tools/gadget_models.py)",
            fromGame);
        return true;
    }
    Log("gadget meshes: NOT available, %s failed (0x%08X)", error.step,
        static_cast<unsigned>(error.result));
    return false;
}

bool CreateHudLayer();  // the HUD in VR, below

bool MakeSkipRing() {
    skipring::Error error;  // the cutscene skip's ring (game/CutsceneSkip.h)
    if (skipring::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("skip: the ring is ready");
        return true;
    }
    Log("skip: the ring is NOT available, %s failed (0x%08X); holding A still skips",
        error.step, static_cast<unsigned>(error.result));
    return false;
}

bool MakeCalibrationPanel() {
    calpanel::Error error;  // the calibration prompt's panel (game/CalibrationPrompt.h)
    if (calpanel::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("calibrate: the prompt's panel is ready");
        return true;
    }
    Log("calibrate: the prompt's panel is NOT available, %s failed (0x%08X); the prompt is "
        "only buzzes", error.step, static_cast<unsigned>(error.result));
    return false;
}

// Native stereo's warp (native_stereo.txt at start only; MakePipelines skips it otherwise).
bool MakeStereoReproject() {
    stereoreproject::Error error;
    if (stereoreproject::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("native stereo: the warp's pipeline is ready");
        return true;
    }
    Log("native stereo: the warp's pipeline is NOT available, %s failed (0x%08X)", error.step,
        static_cast<unsigned>(error.result));
    return false;
}

// The HUD's panel has a swapchain of its own besides its pipeline (xr/HudLayer.cpp). OpenXR
// lets a session make a swapchain at any time, so it waits here with the other overlays
// instead of being made while the session is set up. It is drawn in play while the floating UI
// is on (no_floating_ui.txt turns it off) or hud.txt is there.
bool MakeHud() { return CreateHudLayer(); }

// The comfort vignette (comfort_vignette.txt, and the snap's fade; render/Vignette.h). Not in
// kOverlays: it is made after them, and only when comfort asks for it, so that a player who
// does not use it never has its shaders compiled.
bool MakeVignette() {
    vignette::Error error;
    if (vignette::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("vignette: ready");
        return true;
    }
    Log("vignette: NOT available, %s failed (0x%08X)", error.step,
        static_cast<unsigned>(error.result));
    return false;
}

// The title's background in the Legends red (title_background.txt; render/TitleGrade.h). Not
// in kOverlays: the title is the first thing the headset shows, so it is made right after
// the blit, and only when the grade is wanted (legends, the checks matched).
bool MakeTitleGrade() {
    titlegrade::Error error;
    if (titlegrade::Initialize(g_device, g_swapchainFormat, &error)) {
        Log("title background: the Legends red's pipeline is ready");
        return true;
    }
    Log("title background: the Legends red's pipeline is NOT available, %s failed (0x%08X): "
        "the title is the game's",
        error.step, static_cast<unsigned>(error.result));
    return false;
}

// The overlays in the order they are made, with the names that crash::PipelineAllowed and
// the progress file use (core/LaunchProgress.h, kOverlayPipelines).
struct Overlay {
    const char* name;
    bool (*make)();
};
// The calibration prompt's panel first: it is shown at every start, 2 s into play.
constexpr Overlay kOverlays[] = {
    {"calibration_panel", MakeCalibrationPanel},
    {"stereo_reproject", MakeStereoReproject},  // only with native_stereo.txt at start
    {"highlight", MakeHighlight},
    {"sparks", MakeSparks},
    {"flame", MakeFlame},
    {"bolt", MakeBolt},
    {"realm", MakeRealm},
    {"paper", MakePaper},
    {"gadget_meshes", MakeGadgetMeshes},
    {"hud", MakeHud},
    {"skip_ring", MakeSkipRing},
};
constexpr int kOverlayCount = static_cast<int>(sizeof(kOverlays) / sizeof(kOverlays[0]));

// The calibration prompt's panel in this eye, last over its image, if the runtime asks for it.
void DrawCalibrationPrompt(const XrView& view) {
    prompt::View shown;
    prompt::Panel panel;
    {
        std::lock_guard lock(g_promptMutex);
        if (!g_promptTick || GetTickCount64() - g_promptTick > 500) {
            return;
        }
        shown = g_promptView;
        panel = g_promptPanel;
    }
    if (!shown.visible || !(shown.alpha > 0.0f)) {
        return;
    }
    prompt::Eye eye;
    eye.position[0] = view.pose.position.x;
    eye.position[1] = view.pose.position.y;
    eye.position[2] = view.pose.position.z;
    eye.orientation[0] = view.pose.orientation.x;
    eye.orientation[1] = view.pose.orientation.y;
    eye.orientation[2] = view.pose.orientation.z;
    eye.orientation[3] = view.pose.orientation.w;
    eye.tanLeft = std::tan(view.fov.angleLeft);
    eye.tanRight = std::tan(view.fov.angleRight);
    eye.tanDown = std::tan(view.fov.angleDown);
    eye.tanUp = std::tan(view.fov.angleUp);
    float corners[4][4];
    prompt::Corners(panel, eye, corners);
    calpanel::Draw(g_list, corners, shown.alpha, shown.done, shown.progress);
}

// The cutscene skip's ring in this eye, last over its image (game/CutsceneSkip.h). In the
// player's eyes (`vr`): head-locked, lower centre, 1.5 m ahead, from the head between the two
// eyes. On the screen (the game's camera): a fixed place in the image, lower centre, so that
// it is on the floating screen. While the skip runs, the image is dimmed under it.
void DrawSkipRing(const XrView* views, uint32_t eye, bool stereo, bool vr) {
    float fill = 0.0f, alpha = 0.0f;
    bool skipping = false;
    if (!skipring::Ready() || !cutsceneskip::Ring(&fill, &alpha, &skipping)) {
        return;
    }
    if (skipping) {
        skipring::Dim(g_list, alpha);
    }
    float corners[4][4];
    if (vr) {
        const XrView& view = views[stereo ? eye : 1];
        const XrPosef& a = views[0].pose;
        const XrPosef& b = views[1].pose;
        // In stereo, the head between the eyes; in mono both eyes show the right eye's image.
        const float head[3] = {stereo ? 0.5f * (a.position.x + b.position.x) : b.position.x,
                               stereo ? 0.5f * (a.position.y + b.position.y) : b.position.y,
                               stereo ? 0.5f * (a.position.z + b.position.z) : b.position.z};
        const float headQ[4] = {b.orientation.x, b.orientation.y, b.orientation.z,
                                b.orientation.w};
        const cutsceneskip::Quad quad = cutsceneskip::Place(head, headQ);
        prompt::Panel panel;
        for (int i = 0; i < 3; ++i) {
            panel.centre[i] = quad.centre[i];
            panel.right[i] = quad.right[i];
            panel.up[i] = quad.up[i];
        }
        prompt::Eye shownEye;
        shownEye.position[0] = view.pose.position.x;
        shownEye.position[1] = view.pose.position.y;
        shownEye.position[2] = view.pose.position.z;
        shownEye.orientation[0] = view.pose.orientation.x;
        shownEye.orientation[1] = view.pose.orientation.y;
        shownEye.orientation[2] = view.pose.orientation.z;
        shownEye.orientation[3] = view.pose.orientation.w;
        shownEye.tanLeft = std::tan(view.fov.angleLeft);
        shownEye.tanRight = std::tan(view.fov.angleRight);
        shownEye.tanDown = std::tan(view.fov.angleDown);
        shownEye.tanUp = std::tan(view.fov.angleUp);
        prompt::Corners(panel, shownEye, corners);
    } else {
        const float xs[4] = {-1.0f, 1.0f, -1.0f, 1.0f};
        const float ys[4] = {1.0f, 1.0f, -1.0f, -1.0f};
        for (int c = 0; c < 4; ++c) {
            corners[c][0] = cutsceneskip::kScreenX + xs[c] * cutsceneskip::kScreenHalfW;
            corners[c][1] = cutsceneskip::kScreenY + ys[c] * cutsceneskip::kScreenHalfH;
            corners[c][2] = 0.5f;
            corners[c][3] = 1.0f;
        }
    }
    skipring::Draw(g_list, corners, alpha, fill, skipping);
}

// Once a frame, on the XR thread, before anything is drawn. Makes one pipeline at most.
void MakePipelines() {
    if (!g_device || g_swapchainFormat == DXGI_FORMAT_UNKNOWN) {
        return;
    }
    const uint64_t now = GetTickCount64();
    if (g_maker.named && now >= g_maker.namedUntil) {
        crash::EndPipeline(g_maker.named);
        g_maker.named = nullptr;
    }
    if (!g_maker.blitTried) {
        if (++g_maker.frames > kBlitAfterFrames) {
            g_maker.blitTried = true;
            MakeNamed("xr_blit", [] { return CreateBlitPso("xr_blit", &g_blitPso); });
        }
        return;
    }
    if (!g_blitPso) {
        return;
    }
    if (!g_maker.titleGradeTried && titlebg::Wanted() && !g_maker.named) {
        g_maker.titleGradeTried = true;
        if (crash::PipelineAllowed("title_grade")) {
            MakeNamed("title_grade", MakeTitleGrade);
        }
        return;
    }
    // The VR main menu's 3D lobby (render/MenuLobby.h), just before the realm's own pipeline so
    // the realm's first image has it; no_menu_lobby_pipeline.txt and safe mode leave the realm
    // flat (main_menu.txt `lobby flat` too).
    static bool lobbyTried = false;
    if (!lobbyTried && mainmenuxr::RealmWanted() && !g_maker.named) {
        lobbyTried = true;
        if (mainmenuxr::LobbyWanted() && crash::PipelineAllowed("menu_lobby")) {
            MakeNamed("menu_lobby", mainmenuxr::MakeLobby);
            return;
        }
    }
    // The VR main menu's realm (xr/MainMenuXr.h), right after the blit: the boot's black until
    // it is made; no_menu_realm_pipeline.txt and safe mode keep the black.
    static bool realmTried = false;
    if (!realmTried && mainmenuxr::RealmWanted() && !g_maker.named) {
        realmTried = true;
        if (crash::PipelineAllowed("menu_realm")) {
            MakeNamed("menu_realm", mainmenuxr::MakeRealm);
        }
        return;
    }
    // The seamless boot (seamless_boot.txt): the vignette's pass right after the blit, while the
    // headset is still black, so that it is there for the fade-in and its compile never shows.
    if (!g_maker.vignetteTried && seamless::FadeWanted() && !g_maker.named) {
        g_maker.vignetteTried = true;
        if (crash::PipelineAllowed("vignette")) {
            MakeNamed("vignette", MakeVignette);
        }
        return;
    }
    if (!g_maker.debugTried && DebugOverlay()) {
        g_maker.debugTried = true;
        MakeNamed("xr_blit_debug", [] { return CreateBlitPso("xr_blit_debug", &g_blitDebugPso); });
        return;
    }
    if (g_maker.gameShownAt == 0 && g_frames[1].slot >= 0) {
        g_maker.gameShownAt = now;
    }
    // The VR menu's panel, the first time the menu opens (not at the start: a player who never
    // claps never has its shaders compiled); no_vr_menu_pipeline.txt leaves it out.
    if (g_vrMenuWanted && !g_vrMenuTried && !g_maker.named) {
        g_vrMenuTried = true;
        if (crash::PipelineAllowed("vr_menu")) {
            MakeNamed("vr_menu", MakeVrMenuPanel);
        }
        return;
    }
    if (g_maker.nextOverlay >= kOverlayCount) {
        // The sharpened blit (upscale.txt, docs/UPSCALE.md), after all of the others, or at once
        // when the file asks for it later; no_sharpen_pipeline.txt leaves it out.
        if (!g_maker.sharpenTried && upscale::Current().sharpen > 0.0f && !g_maker.named &&
            now - g_maker.lastMadeAt >= kOverlaysApartMs) {
            g_maker.sharpenTried = true;
            if (crash::PipelineAllowed("sharpen")) {
                MakeNamed("sharpen", [] { return CreateBlitPso("xr_blit_sharp", &g_blitSharpPso); });
            }
            return;
        }
        // The comfort vignette, after all of the others, 3 s after the last one (or at once
        // when a comfort file asks for it later); no_vignette_pipeline.txt leaves it out.
        if (!g_maker.vignetteTried && VignetteWanted() && !g_maker.named &&
            now - g_maker.lastMadeAt >= kOverlaysApartMs) {
            g_maker.vignetteTried = true;
            if (crash::PipelineAllowed("vignette")) {
                MakeNamed("vignette", MakeVignette);
            }
            return;
        }
        // The window's copies (window_sparks.txt) wait for all of the headset's, and for the
        // last one's 2 s in the progress file, so that two are never made at once.
        if (!g_maker.named) {
            capture::AllowWindowPainters();
        }
        return;
    }
    if (g_maker.gameShownAt == 0 || now - g_maker.gameShownAt < kOverlaysAfterMs ||
        now - g_maker.lastMadeAt < kOverlaysApartMs) {
        return;
    }
    while (g_maker.nextOverlay < kOverlayCount) {
        const Overlay& overlay = kOverlays[g_maker.nextOverlay++];
        if (overlay.make == MakeStereoReproject && !maindepth::StereoAtStart()) {
            continue;  // native stereo is off: nothing to make
        }
        if (crash::PipelineAllowed(overlay.name)) {  // or it says why not, and the next is tried
            MakeNamed(overlay.name, overlay.make);
            return;
        }
    }
}

// The scabbard's highlight as the headset was given it, for one log line a second while it
// is there. On the 2026-12-03 NVIDIA build the owner saw no highlight while the log said
// "highlight: ON", and its shaders draw the same as before on WARP and on his GPU
// (tests/highlight_selftest.cpp): this line says whether the line reached the headset at
// all, how strong, and where in the image.
struct HighlightSeen {
    int images = 0;          // headset images that had it
    float strongest = 0.0f;  // its strength there (the fade, 0..1)
    float mouth[2] = {};     // the first shown point, in the image (x: -aspect..aspect, y: -1..1)
    int points = 0;          // of its 9, shown
    bool pipeline = false;   // the pipeline was there to draw it
    uint64_t since = 0;
};
HighlightSeen g_highlightSeen;  // XR thread only

// game_depth.txt: whether the gadget meshes get the game's depth, logged when it changes (XR
// thread only).
void NoteGadgetDepth(bool on, bool frameHasDepth, bool used, bool scaled = false) {
    static int last = -1;
    const int now = !on ? 0 : used ? (scaled ? 4 : 1) : frameHasDepth ? 2 : 3;
    if (now == last) {
        return;
    }
    last = now;
    Log("game depth: the gadget meshes %s",
        now == 0   ? "have their own depth only (no game_depth.txt)"
        : now == 1 ? "are hidden behind the game's surfaces (its depth of the same image)"
        : now == 4 ? "are hidden behind the game's surfaces (its depth of the same image, at the "
                     "game's render size under its upscaler, read stretched)"
        : now == 2 ? "do NOT use the game's depth: native stereo warps this image"
                   : "do NOT use the game's depth yet: no copy with this image (main depth not "
                     "found, or game_depth.txt was not there at start)");
}

// game_depth.txt stereo_light=: where the right eye's gadgets read their light, logged when it
// changes (XR thread only): 0 its own image (no pair, or `own`), 1 the left eye's image of the
// same native stereo pair (both eyes lit the same).
void NoteGadgetStereoLight(int now, bool wanted) {
    static int last = -1;
    if (now == last) {
        return;
    }
    last = now;
    Log("gadget light: the right eye's gadgets %s",
        now == 1  ? "read their light from the LEFT eye's image of the same pair, at the place "
                    "the left eye's read it: both eyes lit the same (stereo_light=left)"
        : wanted  ? "read their light from their own image (no native stereo pair with both "
                    "images here)"
                  : "read their light from their own image (stereo_light=own)");
}

void NoteHighlight(const glow::Glow& glow) {
    if (!(glow.strength > 0.0f)) {
        return;
    }
    HighlightSeen& seen = g_highlightSeen;
    ++seen.images;
    seen.pipeline = highlight::Ready();
    if (glow.strength >= seen.strongest) {
        seen.strongest = glow.strength;
        seen.points = 0;
        for (int i = glow::kPoints - 1; i >= 0; --i) {
            if (glow.point[i][3] > 0.0f) {
                ++seen.points;
                seen.mouth[0] = glow.point[i][0];
                seen.mouth[1] = glow.point[i][1];
            }
        }
    }
}

void LogHighlight() {
    HighlightSeen& seen = g_highlightSeen;
    const uint64_t now = GetTickCount64();
    if (seen.since == 0) {
        seen.since = now;
    }
    if (now - seen.since < 1000) {
        return;
    }
    if (seen.images > 0) {
        Log("highlight: in %d headset images in the last second%s, up to strength %.2f, %d of "
            "9 points shown, the mouth at (%.2f, %.2f) of the image",
            seen.images, seen.pipeline ? "" : " (NO pipeline to draw it)", seen.strongest,
            seen.points, seen.mouth[0], seen.mouth[1]);
    }
    seen = HighlightSeen();
    seen.since = now;
}

// fix/fg-pingpong-all (render/FgOverlayHold.h, game_fg.txt overlay_hold=): each eye's overlays for
// the made frame it shows (held halfway between its two real images), and the 10 s line.
capture::RenderedView g_madeView[2];
struct FgOverlaySeen {
    uint64_t since = 0;
    uint32_t made[2] = {0, 0};     // made frames shown with the overlays held
    uint32_t notHeld = 0;          // made frames shown with overlay_hold=0
    uint32_t noBefore = 0;         // made frames shown without the earlier image's view
    fgoverlay::ViewCounts kinds;
    uint32_t prompts = 0;          // made frames whose world prompts were moved
    uint32_t meshDepthMoved = 0;   // made frames whose gadget meshes read the game's depth moved
    double turnPx = 0.0, turnMost = 0.0;
    uint32_t turns = 0;
};
FgOverlaySeen g_fgOverlaySeen;

// The view whose overlays go over this eye's image: the made frame's held one, or the image's own.
const capture::RenderedView& OverlayView(uint32_t eye, bool madeShown, const capture::RenderedView& own,
                                         fgoverlay::Shift* shift) {
    *shift = fgoverlay::Shift();
    if (!madeShown || eye > 1 || !own.vr) return own;
    FgOverlaySeen& seen = g_fgOverlaySeen;
    if (!gamefg::OverlayHold()) {
        ++seen.notHeld;
        return own;
    }
    float t = 0.5f;
    const capture::RenderedView* before = fsrfg::MadeBefore(static_cast<int>(eye), &t);
    if (!before || !before->vr) {
        ++seen.noBefore;
        return own;
    }
    *shift = fgoverlay::HoldView(*before, own, t, &g_madeView[eye], &seen.kinds);
    ++seen.made[eye];
    if (shift->ok) {
        float dx = 0.0f, dy = 0.0f;
        fgoverlay::ShiftPixels(*shift, static_cast<float>(g_swapchainWidth), static_cast<float>(g_swapchainHeight),
                               &dx, &dy);
        const double px = std::sqrt(static_cast<double>(dx) * dx + static_cast<double>(dy) * dy);
        seen.turnPx += px;
        if (px > seen.turnMost) seen.turnMost = px;
        ++seen.turns;
    }
    return g_madeView[eye];
}

// Kanashibari's realm in the eyes (render/Realm.h): the 10 s line while it is drawn.
struct RealmSeen {
    uint64_t since = 0;
    uint32_t images = 0, made = 0, withDepth = 0;
    uint32_t bodies = 0, marks = 0, sprites = 0, dims = 0;
};
RealmSeen g_realmSeen;
uint64_t g_realmLastDrawn = 0;  // the first image of each opening is logged

void NoteRealm(const realm::Drawn& d, bool made) {
    RealmSeen& r = g_realmSeen;
    const uint64_t now = GetTickCount64();
    if (d.marks > 0 || d.sprites > 0 || d.bodies > 0) {
        if (now - g_realmLastDrawn > 2000 && d.ink) {
            Log("Sumigakure: the ink drawn in the eyes (%d capsules of the hands and the blade, %s; %d wisps%s)", d.marks,
                d.depth ? "inked by the game's depth" : "NOT inked: the game's depth is not there", d.sprites,
                made ? "; on a made frame, held" : "");
        } else if (now - g_realmLastDrawn > 2000) {
            Log("realm: drawn in the eyes (%d enemies red, %d capsules, %d sprites, the game's depth %s; the black "
                "sun %s)",
                d.bodies, d.marks, d.sprites, d.depth ? "cuts the marks" : "NOT there: the whole marks are red",
                d.sun ? "in view" : "not in view (or the sun not read)");
        }
        g_realmLastDrawn = now;
        ++r.images;
        r.made += made ? 1u : 0u;
        r.withDepth += d.depth ? 1u : 0u;
        r.bodies += static_cast<uint32_t>(d.bodies);
        r.marks += static_cast<uint32_t>(d.marks);
        r.sprites += static_cast<uint32_t>(d.sprites);
        r.dims += static_cast<uint32_t>(d.dims);
    }
    if (r.since == 0) r.since = now;
    if (now - r.since < 10000) return;
    if (r.images > 0) {
        Log("realm 10 s: drawn on %u eye images (%u of them made frames, held), the game's depth on %u; on average "
            "%.1f enemies red, %.1f capsules, %.1f sprites; the onryo's own dimmed on %u",
            r.images, r.made, r.withDepth, static_cast<double>(r.bodies) / r.images,
            static_cast<double>(r.marks) / r.images, static_cast<double>(r.sprites) / r.images, r.dims);
    }
    r = RealmSeen();
    r.since = now;
}

void LogFgOverlays() {
    FgOverlaySeen& seen = g_fgOverlaySeen;
    const uint64_t now = GetTickCount64();
    if (seen.since == 0) seen.since = now;
    if (now - seen.since < 10000) return;
    uint32_t later = 0, lost = 0;
    fsrfg::TakeGapCounts(&later, &lost);
    if (seen.made[0] || seen.made[1] || seen.notHeld || seen.noBefore) {
        const fgoverlay::ViewCounts& k = seen.kinds;
        Log("fg overlays 10 s: overlay_hold=%d: made frames with the overlays held halfway left %u right %u, as "
            "the newer image has them %u (overlay_hold=0), without the earlier image %u; held / moved by the "
            "camera's turn only: highlights and markers %u/%u, sparks %u/%u, fire %u/%u, gadget meshes %u/%u, "
            "Kanashibari's realm %u/%u, Gofu's papers %u/%u, Ikazuchi's bolt %u/%u; the "
            "game's world prompts moved on %u made frames; the gadget meshes' depth test read the newer image's "
            "depth moved by the turn on %u; the camera's turn on a made frame %.1f px on average "
            "(most %.1f, %u frames): what the overlays were off by before; pairs the headset missed: made frame "
            "later than halfway %u, not held %u; across a cut (as the newer image has them) %u",
            gamefg::OverlayHold() ? 1 : 0, seen.made[0], seen.made[1], seen.notHeld, seen.noBefore,
            k.glows.held, k.glows.shifted, k.sparks.held, k.sparks.shifted, k.flame.held, k.flame.shifted,
            k.meshes.held, k.meshes.shifted, k.realm.held, k.realm.shifted, k.papers.held, k.papers.shifted,
            k.bolt.held, k.bolt.shifted, seen.prompts, seen.meshDepthMoved,
            seen.turns ? seen.turnPx / seen.turns : 0.0, seen.turnMost, seen.turns, later, lost, k.cuts);
    }
    seen = FgOverlaySeen();
    seen.since = now;
}

void RenderPanel(const XrView& view, D3D12_CPU_DESCRIPTOR_HANDLE rtv,
                 D3D12_GPU_DESCRIPTOR_HANDLE srv) {
    // Made the first time it is drawn (MakePipelines).
    static bool tried = false;
    if (!g_panelPso && !tried) {
        tried = true;
        if (crash::PipelineAllowed("panel")) {
            MakeNamed("panel", [] { return CreatePanelPipeline(); });
        }
    }
    if (!g_panelPso) {
        return;
    }
    constexpr float kNear = 0.05f;
    constexpr float kFar = 100.0f;
    using namespace DirectX;
    const XrPosef& pose = view.pose;
    const XrFovf& fov = view.fov;
    const XMMATRIX camera =
        XMMatrixRotationQuaternion(
            XMVectorSet(pose.orientation.x, pose.orientation.y, pose.orientation.z,
                        pose.orientation.w)) *
        XMMatrixTranslation(pose.position.x, pose.position.y, pose.position.z);
    const XMMATRIX viewMatrix = XMMatrixInverse(nullptr, camera);
    const XMMATRIX projection = XMMatrixPerspectiveOffCenterRH(
        kNear * std::tan(fov.angleLeft), kNear * std::tan(fov.angleRight),
        kNear * std::tan(fov.angleDown), kNear * std::tan(fov.angleUp), kNear, kFar);
    // The shader casts a ray per pixel to the 1.6 x 0.9 m panel 2 m ahead (z = -2), so it
    // needs the way back from the screen to the room.
    const XMMATRIX inverseViewProjection = XMMatrixInverse(nullptr, viewMatrix * projection);
    XMStoreFloat4x4(static_cast<XMFLOAT4X4*>(g_panelConstantMapped),
                    XMMatrixTranspose(inverseViewProjection));

    g_list->SetGraphicsRootSignature(g_panelRoot);
    g_list->SetPipelineState(g_panelPso);
    g_list->SetGraphicsRootConstantBufferView(
        0, g_panelConstantBuffer->GetGPUVirtualAddress());
    ID3D12DescriptorHeap* heaps[] = {g_srvHeap};
    g_list->SetDescriptorHeaps(1, heaps);
    g_list->SetGraphicsRootDescriptorTable(1, srv);
    g_list->IASetVertexBuffers(0, 0, nullptr);
    g_list->IASetIndexBuffer(nullptr);
    g_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    g_list->SetGraphicsRoot32BitConstant(2, 0, 0);
    g_list->DrawInstanced(3, 1, 0, 0);
    g_list->SetGraphicsRoot32BitConstant(2, 3, 0);
    g_list->DrawInstanced(3, 1, 0, 0);
}

bool ProjectPoint(const XrView& view, const float point[3], float out[2]) {
    using namespace DirectX;
    const XrPosef& pose = view.pose;
    const XrFovf& fov = view.fov;
    const XMVECTOR orientation =
        XMVectorSet(pose.orientation.x, pose.orientation.y, pose.orientation.z,
                    pose.orientation.w);
    const XMVECTOR right =
        XMVector3Rotate(XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), orientation);
    const XMVECTOR up =
        XMVector3Rotate(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), orientation);
    const XMVECTOR forward =
        XMVector3Rotate(XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f), orientation);
    const XMVECTOR delta = XMVectorSet(point[0] - pose.position.x,
                                       point[1] - pose.position.y,
                                       point[2] - pose.position.z, 0.0f);
    const float depth = XMVectorGetX(XMVector3Dot(delta, forward));
    if (depth < 0.05f) {
        static uint64_t lastLog = 0;
        const uint64_t now = GetTickCount64();
        if (now - lastLog >= 1000) {
            lastLog = now;
            Log("vr: project reject depth=%.3f point=(%.2f,%.2f,%.2f) view=(%.2f,%.2f,%.2f)",
                depth, point[0], point[1], point[2], pose.position.x, pose.position.y,
                pose.position.z);
        }
        return false;
    }
    const float tanX = std::max(std::fabs(std::tan(fov.angleLeft)),
                                std::fabs(std::tan(fov.angleRight)));
    const float tanY = std::max(std::fabs(std::tan(fov.angleDown)),
                                std::fabs(std::tan(fov.angleUp)));
    if (tanX < 1e-4f || tanY < 1e-4f) {
        return false;
    }
    out[0] = XMVectorGetX(XMVector3Dot(delta, right)) / (depth * tanX);
    out[1] = XMVectorGetX(XMVector3Dot(delta, up)) / (depth * tanY);
    return true;
}

void AddArmSegments(const XrView& view, float data[37]) {
    const float headPosition[3] = {view.pose.position.x, view.pose.position.y,
                                   view.pose.position.z};
    const float headOrientation[4] = {view.pose.orientation.x, view.pose.orientation.y,
                                      view.pose.orientation.z, view.pose.orientation.w};
    using namespace DirectX;
    const XMVECTOR headRotation =
        XMVectorSet(headOrientation[0], headOrientation[1], headOrientation[2],
                    headOrientation[3]);
    const XMVECTOR right =
        XMVector3Rotate(XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), headRotation);
    const XMVECTOR up =
        XMVector3Rotate(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), headRotation);
    const XMVECTOR forward =
        XMVector3Rotate(XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f), headRotation);
    const float head[3] = {headPosition[0], headPosition[1], headPosition[2]};
    const float rightV[3] = {XMVectorGetX(right), XMVectorGetY(right), XMVectorGetZ(right)};
    const float upV[3] = {XMVectorGetX(up), XMVectorGetY(up), XMVectorGetZ(up)};
    const float forwardV[3] = {XMVectorGetX(forward), XMVectorGetY(forward),
                               XMVectorGetZ(forward)};

    constexpr float kUpper = 0.28f;
    constexpr float kForearm = 0.26f;
    for (int hand = 0; hand < 2; ++hand) {
        float handPosition[3]{};
        float handOrientation[4]{};
        bool simulated = false;
        if (!xr::HandPose(hand, handPosition, handOrientation)) {
            // Debug fallback: place the hands in front of the head so the arm
            // renderer/IK can be verified while the controllers are asleep.
            const float side = hand == 0 ? -1.0f : 1.0f;
            handPosition[0] = head[0] + forwardV[0] * 0.55f + rightV[0] * side * 0.22f -
                              upV[0] * 0.05f;
            handPosition[1] = head[1] + forwardV[1] * 0.55f + rightV[1] * side * 0.22f -
                              upV[1] * 0.05f;
            handPosition[2] = head[2] + forwardV[2] * 0.55f + rightV[2] * side * 0.22f -
                              upV[2] * 0.05f;
            simulated = true;
        }
        const float side = hand == 0 ? -1.0f : 1.0f;
        float shoulder[3] = {
            head[0] + rightV[0] * side * 0.18f - upV[0] * 0.15f + forwardV[0] * 0.12f,
            head[1] + rightV[1] * side * 0.18f - upV[1] * 0.15f + forwardV[1] * 0.12f,
            head[2] + rightV[2] * side * 0.18f - upV[2] * 0.15f + forwardV[2] * 0.12f};

        float delta[3] = {handPosition[0] - shoulder[0], handPosition[1] - shoulder[1],
                          handPosition[2] - shoulder[2]};
        float distance = std::sqrt(delta[0] * delta[0] + delta[1] * delta[1] +
                                   delta[2] * delta[2]);
        const float minReach = 0.12f;
        const float maxReach = kUpper + kForearm - 0.01f;
        if (distance < minReach) {
            distance = minReach;
        } else if (distance > maxReach) {
            distance = maxReach;
        }
        const float inv = 1.0f / distance;
        const float dir[3] = {delta[0] * inv, delta[1] * inv, delta[2] * inv};
        const float along =
            (kUpper * kUpper - kForearm * kForearm + distance * distance) /
            (2.0f * distance);
        const float bend =
            std::sqrt(std::max(0.0f, kUpper * kUpper - along * along));
        float pole[3] = {upV[0] - dir[0] * (upV[0] * dir[0] + upV[1] * dir[1] +
                                            upV[2] * dir[2]),
                         upV[1] - dir[1] * (upV[0] * dir[0] + upV[1] * dir[1] +
                                            upV[2] * dir[2]),
                         upV[2] - dir[2] * (upV[0] * dir[0] + upV[1] * dir[1] +
                                            upV[2] * dir[2])};
        float poleLength =
            std::sqrt(pole[0] * pole[0] + pole[1] * pole[1] + pole[2] * pole[2]);
        if (poleLength < 0.001f) {
            pole[0] = 0.0f;
            pole[1] = -1.0f;
            pole[2] = 0.0f;
            poleLength = 1.0f;
        }
        pole[0] /= poleLength;
        pole[1] /= poleLength;
        pole[2] /= poleLength;
        const float elbow[3] = {shoulder[0] + dir[0] * along - pole[0] * bend,
                               shoulder[1] + dir[1] * along - pole[1] * bend,
                               shoulder[2] + dir[2] * along - pole[2] * bend};

        float shoulderNdc[2]{};
        float elbowNdc[2]{};
        float handNdc[2]{};
        if (!ProjectPoint(view, shoulder, shoulderNdc) ||
            !ProjectPoint(view, elbow, elbowNdc) ||
            !ProjectPoint(view, handPosition, handNdc)) {
            continue;
        }
        const int base = 8 + hand * 8;
        data[base + 0] = shoulderNdc[0];
        data[base + 1] = shoulderNdc[1];
        data[base + 2] = elbowNdc[0];
        data[base + 3] = elbowNdc[1];
        data[base + 4] = elbowNdc[0];
        data[base + 5] = elbowNdc[1];
        data[base + 6] = handNdc[0];
        data[base + 7] = handNdc[1];
        (void)simulated;
    }
}

void FillBody(const XrView& view, float body[16], int pass) {
    for (int i = 0; i < 16; ++i) {
        body[i] = -2.0f;
    }
    using namespace DirectX;
    const XrPosef& pose = view.pose;
    const XMVECTOR rotation =
        XMVectorSet(pose.orientation.x, pose.orientation.y, pose.orientation.z,
                    pose.orientation.w);
    const XMVECTOR right =
        XMVector3Rotate(XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), rotation);
    const XMVECTOR up =
        XMVector3Rotate(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), rotation);
    const XMVECTOR forward =
        XMVector3Rotate(XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f), rotation);
    const float head[3] = {pose.position.x, pose.position.y, pose.position.z};
    const float r[3] = {XMVectorGetX(right), XMVectorGetY(right), XMVectorGetZ(right)};
    const float u[3] = {XMVectorGetX(up), XMVectorGetY(up), XMVectorGetZ(up)};
    const float f[3] = {XMVectorGetX(forward), XMVectorGetY(forward), XMVectorGetZ(forward)};

    const float base[3] = {head[0] + f[0] * 0.90f, head[1] + f[1] * 0.90f,
                           head[2] + f[2] * 0.90f};
    const float pelvis[3] = {base[0] - u[0] * 0.45f, base[1] - u[1] * 0.45f,
                             base[2] - u[2] * 0.45f};
    const float chest[3] = {base[0] - u[0] * 0.22f, base[1] - u[1] * 0.22f,
                            base[2] - u[2] * 0.22f};
    const float neck[3] = {base[0] - u[0] * 0.05f, base[1] - u[1] * 0.05f,
                           base[2] - u[2] * 0.05f};
    float hip[2][3]{};
    float foot[2][3]{};
    float knee[2][3]{};
    for (int side = 0; side < 2; ++side) {
        const float sign = side == 0 ? -1.0f : 1.0f;
        hip[side][0] = pelvis[0] + r[0] * sign * 0.10f;
        hip[side][1] = pelvis[1] + r[1] * sign * 0.10f;
        hip[side][2] = pelvis[2] + r[2] * sign * 0.10f;
        knee[side][0] = hip[side][0] - u[0] * 0.30f;
        knee[side][1] = hip[side][1] - u[1] * 0.30f;
        knee[side][2] = hip[side][2] - u[2] * 0.30f;
        foot[side][0] = base[0] - u[0] * 0.75f + r[0] * sign * 0.10f;
        foot[side][1] = base[1] - u[1] * 0.75f + r[1] * sign * 0.10f;
        foot[side][2] = base[2] - u[2] * 0.75f + r[2] * sign * 0.10f;
    }
    const float katanaStart[3] = {hip[0][0] - f[0] * 0.10f + u[0] * 0.05f,
                                  hip[0][1] - f[1] * 0.10f + u[1] * 0.05f,
                                  hip[0][2] - f[2] * 0.10f + u[2] * 0.05f};
    const float katanaEnd[3] = {hip[0][0] - f[0] * 0.90f - u[0] * 0.25f,
                                hip[0][1] - f[1] * 0.90f - u[1] * 0.25f,
                                hip[0][2] - f[2] * 0.90f - u[2] * 0.25f};
    const float bowStart[3] = {chest[0] - r[0] * 0.18f - f[0] * 0.05f,
                               chest[1] - r[1] * 0.18f - f[1] * 0.05f,
                               chest[2] - r[2] * 0.18f - f[2] * 0.05f};
    const float bowMid[3] = {chest[0] - r[0] * 0.30f - f[0] * 0.25f,
                             chest[1] - r[1] * 0.30f - f[1] * 0.25f,
                             chest[2] - r[2] * 0.30f - f[2] * 0.25f};
    const float bowEnd[3] = {chest[0] - r[0] * 0.18f - f[0] * 0.45f,
                             chest[1] - r[1] * 0.18f - f[1] * 0.45f,
                             chest[2] - r[2] * 0.18f - f[2] * 0.45f};
    const float quiverStart[3] = {chest[0] + r[0] * 0.15f - f[0] * 0.10f,
                                  chest[1] + r[1] * 0.15f - f[1] * 0.10f,
                                  chest[2] + r[2] * 0.15f - f[2] * 0.10f};
    const float quiverEnd[3] = {pelvis[0] + r[0] * 0.22f + f[0] * 0.05f,
                                pelvis[1] + r[1] * 0.22f + f[1] * 0.05f,
                                pelvis[2] + r[2] * 0.22f + f[2] * 0.05f};

    const float* upper[4][2] = {
        {pelvis, chest}, {chest, neck}, {hip[0], knee[0]}, {hip[1], knee[1]},
    };
    const float* lower[4][2] = {
        {knee[0], foot[0]}, {knee[1], foot[1]}, {hip[0], hip[1]}, {neck, head},
    };
    const float* equipment[4][2] = {
        {katanaStart, katanaEnd}, {bowStart, bowMid}, {bowMid, bowEnd},
        {quiverStart, quiverEnd},
    };
    const float* (*segments)[2] = pass == 0 ? upper : (pass == 1 ? lower : equipment);
    for (int i = 0; i < 4; ++i) {
        float start[2]{};
        float end[2]{};
        if (!ProjectPoint(view, segments[i][0], start) ||
            !ProjectPoint(view, segments[i][1], end)) {
            continue;
        }
        body[i * 4 + 0] = start[0];
        body[i * 4 + 1] = start[1];
        body[i * 4 + 2] = end[0];
        body[i * 4 + 3] = end[1];
    }
}

void SetOverlayConstants(const XrView& view, bool panelMode) {
    float data[45]{};
    data[4] = -2.0f;
    data[5] = -2.0f;
    data[6] = -2.0f;
    data[7] = -2.0f;
    for (int i = 0; i < 4; ++i) {
        data[8 + i * 4] = -2.0f;
        data[9 + i * 4] = -2.0f;
        data[10 + i * 4] = -2.0f;
        data[11 + i * 4] = -2.0f;
    }
    data[24] = -2.0f;
    data[25] = -2.0f;
    data[26] = -2.0f;
    data[27] = -2.0f;
    data[28] = 0.0f;
    data[29] = 0.0f;
    data[30] = 0.0f;
    data[31] = 0.0f;
    if (!DebugOverlay()) {
        g_list->SetGraphicsRoot32BitConstants(1, 45, data, 0);
        // -2 is nothing. With 0, each line was a dot in the middle of the view.
        float noBody[16];
        std::fill(std::begin(noBody), std::end(noBody), -2.0f);
        g_list->SetGraphicsRoot32BitConstants(2, 16, noBody, 0);
        return;
    }

    float position[3]{};
    float orientation[4]{};
    if (xr::HandPose(0, position, orientation)) {
        float ndc[2]{};
        if (ProjectPoint(view, position, ndc)) {
            data[0] = ndc[0];
            data[1] = ndc[1];
            data[2] = 1.0f;
        }
    }
    if (xr::HandPose(1, position, orientation)) {
        using namespace DirectX;
        const XMVECTOR rotation = XMVectorSet(orientation[0], orientation[1], orientation[2],
                                              orientation[3]);
        const XMVECTOR forward =
            XMVector3Rotate(XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f), rotation);
        const float tip[3] = {position[0] + XMVectorGetX(forward) * 0.8f,
                              position[1] + XMVectorGetY(forward) * 0.8f,
                              position[2] + XMVectorGetZ(forward) * 0.8f};
        float startNdc[2]{};
        float tipNdc[2]{};
        if (ProjectPoint(view, position, startNdc) && ProjectPoint(view, tip, tipNdc)) {
            data[4] = startNdc[0];
            data[5] = startNdc[1];
            data[6] = tipNdc[0];
            data[7] = tipNdc[1];
        }
    }

    AddArmSegments(view, data);
    float body[16]{};
    FillBody(view, body, 0);

    const float targetBottom[3] = {0.0f, -0.35f, -1.2f};
    const float targetTop[3] = {0.0f, 0.35f, -1.2f};
    float targetStart[2]{};
    float targetEnd[2]{};
    if (ProjectPoint(view, targetBottom, targetStart) && ProjectPoint(view, targetTop, targetEnd)) {
        data[24] = targetStart[0];
        data[25] = targetStart[1];
        data[26] = targetEnd[0];
        data[27] = targetEnd[1];
    }

    data[28] = TrainingMode() ? 1.0f : 0.0f;
    data[29] = static_cast<float>(g_trainingMelee.load(std::memory_order_relaxed));
    data[30] = static_cast<float>(g_trainingBow.load(std::memory_order_relaxed));
    data[31] = (g_handPoseValid[0].load(std::memory_order_relaxed) &&
                g_handPoseValid[1].load(std::memory_order_relaxed))
                   ? 1.0f
                   : 0.0f;

    using namespace DirectX;
    const XrPosef& pose = view.pose;
    const XrFovf& fov = view.fov;
    data[32] = pose.position.x;
    data[33] = pose.position.y;
    data[34] = pose.position.z;
    data[35] = 0.0f;
    data[36] = pose.orientation.x;
    data[37] = pose.orientation.y;
    data[38] = pose.orientation.z;
    data[39] = pose.orientation.w;
    data[40] = std::tan(fov.angleLeft);
    data[41] = std::tan(fov.angleRight);
    data[42] = std::tan(fov.angleDown);
    data[43] = std::tan(fov.angleUp);
    data[44] = panelMode ? 1.0f : 0.0f;
    static uint64_t lastOverlayLog = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastOverlayLog >= 1000) {
        lastOverlayLog = now;
        Log("vr: overlay hand=(%.2f,%.2f,on=%.0f) arm0=(%.2f,%.2f)->(%.2f,%.2f) panel=%d",
            data[0], data[1], data[2], data[8], data[9], data[10], data[11],
            panelMode ? 1 : 0);
    }
    g_list->SetGraphicsRoot32BitConstants(1, 45, data, 0);
    g_list->SetGraphicsRoot32BitConstants(2, 16, body, 0);
}


// The frame-rate cap's state on the game thread (xr/FpsCap.h): the cap now (presents a second,
// 0 none), the time the presents waited in this second, and whether the last view alternated
// eyes (one eye a present).
double g_capRate = 0.0;
int64_t g_capWaitTicks = 0;
bool g_capAlternating = false;

void OnGameFrameBody(ID3D12Resource* backbuffer, uint32_t width, uint32_t height);

// Sleeps the game's thread just before its present until the cap's next deadline: the waitable
// timer (high resolution) for all but the last 0.8 ms, then a spin on the clock. Only while the
// XR session runs; the flat game is never capped.
void PaceGamePresent() {
    static LARGE_INTEGER frequency{};
    static fpscap::Pacer pacer;
    static fpscap::Settings settings;
    static uint64_t lastRead = 0;
    static HANDLE timer = nullptr;
    static bool timerTried = false;
    static double loggedRate = -1.0;
    static bool loggedAlternating = false;
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    // B12-C pace=pair: a native pair's second present goes at once (the grid is the pairs').
    // fix/heroine-body: with the cap on the game's thread (its frame-generation call) the pair's
    // second render is known by the render itself, not by a present id (StereoHistory.h PaceSkips).
    if (stereohistory::PaceSkipsThisPresent(syncstereo::PairsPerTick(),
                                            syncstereo::InSecondRender())) {
        return;
    }
    const uint64_t tick = GetTickCount64();
    if (lastRead == 0 || tick - lastRead >= 1000) {
        lastRead = tick;
        bool there = false;
        const std::string text = switches::SwitchText(g_exeDir, fpscap::kFile, &there);
        settings = fpscap::Parse(there, text);
        g_backoffOn.store(settings.backoff, std::memory_order_relaxed);
    }
    // The mode (alternating eyes or not) moves only after 30 presents in a row agree, so a
    // passing frame of the other kind neither restarts the grid nor logs.
    static bool alternating = false;
    static uint32_t disagree = 0;
    if (g_capAlternating == alternating) {
        disagree = 0;
    } else if (++disagree >= 30) {
        alternating = g_capAlternating;
        disagree = 0;
    }
    const bool live = g_active.load(std::memory_order_relaxed) && !exitguard::Exiting();
    const uint64_t periodNs = g_displayPeriodNs.load(std::memory_order_relaxed);
    const double backoff = settings.backoff ? g_backoffCap.load(std::memory_order_relaxed) : 0.0;
    const double rate =
        live ? fpscap::Target(settings, periodNs, alternating, backoff) : 0.0;
    g_capRate = rate;
    if (live && (std::fabs(rate - loggedRate) >= 0.5 || alternating != loggedAlternating)) {
        loggedRate = rate;
        loggedAlternating = alternating;
        const double hz = fpscap::RefreshHz(periodNs);
        if (!settings.on) {
            Log("fps cap: off (fps_cap.txt): the game presents as fast as it can");
        } else if (rate <= 0.0) {
            Log("fps cap: none until the headset's rate is known");
        } else if (backoff > 0.0 && backoff <= rate + 0.01) {
            Log("fps cap: %.0f presents/s (the stall backoff; %s)", rate,
                alternating ? "alternate eye" : "one image a frame");
        } else if (settings.rate > 0.0) {
            Log("fps cap: %.0f presents/s (fps_cap.txt; the headset %.1f Hz, %s)", rate, hz,
                alternating ? "alternate eye" : "one image a frame");
        } else {
            Log("fps cap: %.0f presents/s (%d x %.0f Hz, %s)", rate,
                fpscap::PresentsPerFrame(alternating), hz,
                alternating ? "alternate eye" : "one image a frame");
        }
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    const int64_t deadline =
        pacer.Next(now.QuadPart, fpscap::IntervalTicks(rate, frequency.QuadPart));
    if (deadline <= now.QuadPart) {
        return;
    }
    if (!timerTried) {
        timerTried = true;
        timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                       TIMER_ALL_ACCESS);
        Log("fps cap: %s", timer ? "a high-resolution waitable timer paces the presents"
                                 : "no high-resolution timer: the presents are paced by a spin");
    }
    const int64_t start = now.QuadPart;
    const int64_t part = fpscap::TimerPart100ns(deadline - start, frequency.QuadPart);
    if (timer && part > 0) {
        LARGE_INTEGER due{};
        due.QuadPart = -part;  // relative, in 100 ns
        if (SetWaitableTimerEx(timer, &due, 0, nullptr, nullptr, nullptr, 0)) {
            WaitForSingleObject(timer, 100);
        }
    }
    for (;;) {
        QueryPerformanceCounter(&now);
        if (now.QuadPart >= deadline) break;
        if (!timer && deadline - now.QuadPart > frequency.QuadPart / 500) {
            SwitchToThread();  // more than 2 ms left without the timer
        } else {
            YieldProcessor();
        }
    }
    g_capWaitTicks += now.QuadPart - start;
}

// One caller at a time: the cap waits at the present, or (the game's frame generation
// presenting from AMD's thread) on the game's own thread; for a frame when it moves, both could ask.
std::atomic<bool> g_pacing{false};

void PaceOnce() {
    if (g_pacing.exchange(true, std::memory_order_acquire)) return;
    PaceGamePresent();
    g_pacing.store(false, std::memory_order_release);
}

void OnGameFrame(ID3D12Resource* backbuffer, uint32_t width, uint32_t height, int) {
    // B12-C: this present's engine frame id and its place in the tick (present_key=, pace=).
    stereohistory::NotePresent();
    // The presenting thread, and where the cap waits (render/FrameGenPolicy.h ChoosePace).
    const bool paceHere = upscale::NotePresent();
    OnGameFrameBody(backbuffer, width, height);
    // Last, just before the game's Present (the Present hook calls this first): the cap.
    if (paceHere) PaceOnce();
}

void OnGameFrameBody(ID3D12Resource* backbuffer, uint32_t width, uint32_t height) {
    focus::Tick();
    if (!backbuffer || !width || !height) {
        return;
    }
    // The Present hook already drops nested and TEST presents, so every call here
    // is one real frame. (A GetTickCount64 filter used to run here; its 15.6 ms
    // step limited the headset to 64 images per second.)
    static LARGE_INTEGER frequency{};
    static LARGE_INTEGER last{};
    static uint32_t frames = 0;
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (!frequency.QuadPart) {
        QueryPerformanceFrequency(&frequency);
        last = now;
    }
    ++frames;
    debugpanellayer::NoteGamePresent(width, height);  // the debug panel's graph and rate
    const double elapsedMs = static_cast<double>(now.QuadPart - last.QuadPart) * 1000.0 /
                             static_cast<double>(frequency.QuadPart);
    if (elapsedMs >= 1000.0) {
        const capture::Stats stats = capture::GetStats();
        static capture::Stats previous;
        const double fps = frames * 1000.0 / elapsedMs;
        g_presentRate.store(static_cast<float>(fps), std::memory_order_relaxed);
        // The cap (xr/FpsCap.h): its rate (0 none) and the time a present waited for it.
        const double waitedMs = frames ? static_cast<double>(g_capWaitTicks) * 1000.0 /
                                             static_cast<double>(frequency.QuadPart) / frames
                                       : 0.0;
        g_capWaitTicks = 0;
        Log("game: present fps=%.1f %ux%u captured=%llu skipped=%llu shown=%llu repeated=%llu "
            "cap=%.0f waited=%.2f ms",
            fps, width, height,
            static_cast<unsigned long long>(stats.submitted - previous.submitted),
            static_cast<unsigned long long>(stats.skipped - previous.skipped),
            static_cast<unsigned long long>(stats.shown - previous.shown),
            static_cast<unsigned long long>(stats.repeated - previous.repeated), g_capRate,
            waitedMs);
        previous = stats;
        frames = 0;
        last = now;
    }

    // g_device and g_queue belong to the XR session (WaitForDevice), and are only read here:
    // this used to set them to the first queue the game made, every frame, which on NVIDIA
    // could be a COMPUTE or COPY queue.
    ID3D12Device* device = g_device;
    if (!device || !g_queue) {
        return;
    }
    if (!g_active.load(std::memory_order_relaxed)) {
        return;
    }
    static bool firstGameFrame = false;
    if (!firstGameFrame) {
        firstGameFrame = true;
        crash::Mark(progress::Stage::FirstGameFrame);
    }

    capture::RenderedView view = camera::RenderedViewFor(probe::FrameIndex());
    stereohistory::KeyedView(&view, syncstereo::PairsPerTick());  // B12-C present_key=frame
    if (!g_immersive.load(std::memory_order_relaxed)) {
        view.vr = false;
        view.why = floatui::Why::Unfocused;
    }
    cameramath::ImageTangents(view.tanH, view.tanV, view.aspect, static_cast<float>(width),
                              static_cast<float>(height), &view.tanH, &view.tanV);
    // One eye a present (alternating eyes): the cap is twice the headset's rate. A whole pair a
    // tick (native stereo's eyes=1) or one image: once.
    g_capAlternating = view.vr && view.pair != 0 && !syncstereo::PairsPerTick();
    capture::Submit(backbuffer, probe::PresentQueue(), view, probe::FrameIndex());
}

// --- The HUD in VR (hud.txt; src/xr/HudLayer.cpp, HudLayout.h) ---------------------------
// The edges of the game's image, where its HUD is, on a quad of their own in front of the
// player, which lazily follows the head. The game image itself is shown as before.

bool CreateHudLayer() {
    if (crash::SafeMode()) {
        return false;
    }
    // The debug panel (debug_panel.txt, xr/DebugPanelLayer.h): made when it is first on.
    debugpanellayer::Init(g_device, g_queue, g_session, g_swapchainFormat, g_exeDir);
    // vr-ui-layer: the VR UI window reads ui_window.txt now; made the first time it is shown.
    uiwindowlayer::Init(g_device, g_session, g_swapchainFormat, g_exeDir);
    return hudlayer::Create(g_device, g_session, g_swapchainFormat, g_swapchainWidth,
                            g_swapchainHeight, g_exeDir);
}

float g_worldUiShare = 0.0f;  // WorldUiShare() of this frame, for the prompt line
bool g_promptDowned = false;  // PromptLineShare: Jin is downed (not only low on health)

// The game's prompt line on a quad of its own (hud::PromptPart, xr/WorldUi.h PromptLine): where
// the eyes do not show the game's UI (a fight), while Jin is low on health or downed. Eased as
// the eyes' UI is.
float PromptLineShare() {
    static worldui::PromptLine line;
    static worldui::Ease ease;
    static LARGE_INTEGER last{};
    LARGE_INTEGER now{}, frequency{};
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    float dt = last.QuadPart ? static_cast<float>(static_cast<double>(now.QuadPart - last.QuadPart) /
                                                  static_cast<double>(frequency.QuadPart))
                             : 0.0f;
    last = now;
    if (dt > 0.25f) dt = 0.25f;
    bool healthRead = false, lifeRead = false;
    float health = 0.0f;
    int32_t life = 0;
    realhit::JinState(&healthRead, &health, &lifeRead, &life);
    const bool was = line.need();
    const bool need = line.Update(healthRead, health, lifeRead, life);
    g_promptDowned = lifeRead && life == 2;
    if (need != was) {
        Log("hud: Jin %s (health %.1f of the most seen %.1f, life state %d%s)",
            need ? "needs the game's prompt line (low on health or downed)" : "is past it",
            health, line.most(), life, lifeRead ? "" : ", not read");
    }
    const float wanted = ease.Update(need, dt, hudlayer::CurrentSettings().promptsEase);
    return worldui::PromptShare(g_worldUiShare, wanted);
}

// vr_ui.txt prompts vr (R11, xr/VrUi.h PromptText): the prompt line in the mod's own words for VR,
// on the banners' strip (fitted to its rows), while the game's line would be on its quad (`share` above 0).
// True while the mod's words are up: the game's line (its pad glyph) is then left off its quad.
// When the strip is taken (a new item's banner), the game's line stays as before.
bool VrPromptLine(float share) {
    static bool shown = false;
    static bool lastDowned = false;
    static uint64_t lastAsk = 0;
    const bool want = share > 0.0f && vrui::VrPrompts(vrui::Current(g_exeDir));
    if (!want) {
        if (shown) Log("hud: the prompt line in the mod's words: gone (the need is past)");
        shown = g_vrPromptUp = false;
        return false;
    }
    const uint64_t now = GetTickCount64();
    if (g_promptDowned == lastDowned && now - lastAsk < 250) return shown;  // asked 4 times a second
    lastAsk = now;
    // A prompt (xr/BannerLayout.h Kind::Prompt): it holds the strip while asked, so the Ki and
    // Resolve readouts no longer swap with it every 250 ms (2026-12-15 13:21:12, 26 swaps in 3 s).
    const bool up = debugpanellayer::UpdateBanner(vrui::PromptText(g_promptDowned), 700, 20.0f, -26.0f,
                                                  debugpanellayer::BannerSize::Line,
                                                  debugpanellayer::BannerUse::Prompt);
    if (up != shown || (up && g_promptDowned != lastDowned)) {
        Log("hud: the prompt line in the mod's words: %s", up ? (g_promptDowned ? "DOWNED (the game's line kept off its quad)"
                                                                               : "LOW HEALTH (the game's line kept off its quad)")
                                                            : "the strip is taken (a new item): the game's line instead");
    }
    shown = g_vrPromptUp = up;
    lastDowned = g_promptDowned;
    return up;
}

// While the headset's frame is recorded: the right (or only) image's edges.
void RecordHud(bool haveGame) {
    hudlayer::NewDrawing();
    if (haveGame) hudlayer::SetGameSize(g_frames[1].width, g_frames[1].height);  // vr_ui.txt hud_texture
    if (!haveGame || !g_frames[1].view.vr || ProjectionTest() || ProjectionSliceOne() ||
        !hudlayer::Wanted()) {
        return;
    }
    D3D12_GPU_DESCRIPTOR_HANDLE srv = g_srvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += static_cast<UINT64>(g_frames[1].slot) * g_srvSize;
    // The game's UI target from before and after its UI pass of the same game frame
    // (render/HudSplit.h), when there are both: the HUD then shows only what the UI drew,
    // and its colours come from the "after" image, not the presented one (the UI target is
    // not the backbuffer: bout 128). Without them, the image itself is bound in both places:
    // with the split working that is "nothing" (the same image twice through the mask: no
    // pixel changed, all clear; bout 131: the key showed the sky while the game drew no HUD),
    // and only with the split off the shader uses the key.
    const bool beforeUi = g_frames[1].beforeUi;
    const bool nothing = !beforeUi && g_frames[1].hudNothing;
    D3D12_GPU_DESCRIPTOR_HANDLE before = srv;
    if (beforeUi) {
        before.ptr += static_cast<UINT64>(capture::kSlots) * g_srvSize;
        srv.ptr += static_cast<UINT64>(2 * capture::kSlots) * g_srvSize;
    }
    static int lastNothing = -1;
    if (lastNothing != (nothing ? 1 : 0)) {
        lastNothing = nothing ? 1 : 0;
        if (nothing) Log("hud: nothing to show (the split has no pair: the game drew no HUD)");
    }
    float promptShare = beforeUi ? PromptLineShare() : 0.0f;
    if (VrPromptLine(promptShare)) promptShare = 0.0f;
    hudlayer::Record(g_list, g_srvHeap, srv, before, beforeUi || nothing, promptShare, g_frames[1].tint,
                     g_frames[1].neutralUi);
}

// At the end of the frame: the quads, if they were drawn, at the live head.
int HudQuads(const XrView* views, uint32_t viewCount, XrCompositionLayerQuad* quads,
             int maxQuads) {
    if (viewCount < 2) {
        return 0;
    }
    const float head[3] = {(views[0].pose.position.x + views[1].pose.position.x) * 0.5f,
                           (views[0].pose.position.y + views[1].pose.position.y) * 0.5f,
                           (views[0].pose.position.z + views[1].pose.position.z) * 0.5f};
    const float orientation[4] = {views[0].pose.orientation.x, views[0].pose.orientation.y,
                                  views[0].pose.orientation.z, views[0].pose.orientation.w};
    return hudlayer::Layers(g_space, head, orientation, g_frames[1].view.tanH,
                            g_frames[1].view.tanV, quads, maxQuads);
}

// --- end of the HUD in VR ------------------------------------------------------------------

// --- vr-ui-layer: the VR UI window (ui_window.txt, xr/UiWindow.h, docs/VR-UI-WINDOW.md) ------
// The game's UI on a texture of its own (render/UiTexture.h, the capture: feat/vr-ui-capture) on
// layers of its own: a menu world-locked and curved, the HUD a band low in view, the subtitles a
// strip of their own.

// The capture's UI for the frame shown (render/UiWindowShared.h, feat/vr-ui-capture: its two
// textures, over black and over white, and what is on them), as the window takes it
// (render/UiTexture.h). Built in when the capture's header is in the tree; until then there is
// none, and only ui_window.txt's `stub` test card is shown.
void UiCaptureNow(uiwindowlayer::Source* source) {
    *source = uiwindowlayer::Source{};
#if TSV_VR_UI_CAPTURE
    if (!uiwindow::Enabled()) return;
    uiwindow::Image image;
    if (!uiwindow::Acquire(&image) || !image) return;
    tsv::uitex::Meta& m = source->meta;
    m.valid = true;
    m.matte = true;
    m.width = image.width;
    m.height = image.height;
    m.number = image.number;
    m.gameFrame = image.frame;
    // Stale: the eyes have the UI in them again (Frame::clean false), so the window shows none.
    m.kind = image.stale || image.empty || !image.black ? tsv::uitex::Kind::Empty
             : image.menu                               ? tsv::uitex::Kind::Menu
             : image.hudOnly                            ? tsv::uitex::Kind::Hud
                                                        : tsv::uitex::Kind::Unknown;
    source->black = image.black;
    source->white = image.white;
    source->format = static_cast<DXGI_FORMAT>(image.format);
#endif
}

// Before the headset's frame is recorded: what the window shows this frame.
void DecideUiWindow(bool firstPerson, bool cover) {
    UiCaptureNow(&g_uiWindowSource);
    uiwindow::Inputs in;
    in.play = firstPerson;
    in.screenFromHead = g_screenFromHead;
    in.cover = cover;
    in.inGameMenu = g_uiWindowInGameLast;
    in.meta = g_uiWindowSource.meta;
    uiwindowlayer::Decide(in);
}

// While the headset's frame is recorded (after the HUD's).
void RecordUiWindow() {
    if (uiwindowlayer::CurrentMode() == uiwindow::Mode::Hidden) return;
    uiwindowlayer::Record(g_list, g_srvHeap, g_uiWindowSource);
}

// While the frame's layers are put together: the window's (the HUD band and the subtitles' strip
// in play, in the HUD quads' place and room; out of play a menu's UI on the floating screen's own
// cylinder, just over it: the capture took it out of the screen's image).
struct UiWindowFrame {
    XrCompositionLayerQuad quads[2];
    XrCompositionLayerQuad menuQuad{XR_TYPE_COMPOSITION_LAYER_QUAD};
    XrCompositionLayerCylinderKHR menuCylinder{XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR};
    const XrCompositionLayerBaseHeader* layers[2] = {};
    uint32_t count = 0;  // the band's layers, in play
    bool play = false;   // they take the HUD quads' place
    const XrCompositionLayerBaseHeader* menu = nullptr;  // over the screen
};

// shown: the frame is rendered and not under the black; hudPlace: in play with the HUD shown (no VR
// menu); screenRoom: out of play with a layer to spare.
void UiWindowLayers(UiWindowFrame* w, const XrView* views, uint32_t viewCount, bool shown, bool hudPlace,
                    bool screenRoom, int hudRoom, const XrCompositionLayerBaseHeader* screenLayer) {
    const bool inPlay = hudPlace && uiwindow::ReplacesHudQuads(uiwindowlayer::CurrentMode());
    const uint32_t room = inPlay && hudRoom > 0 ? static_cast<uint32_t>(hudRoom) : 0u;
    if (shown && viewCount >= 2 && room > 0) {
        const float head[3] = {(views[0].pose.position.x + views[1].pose.position.x) * 0.5f,
                               (views[0].pose.position.y + views[1].pose.position.y) * 0.5f,
                               (views[0].pose.position.z + views[1].pose.position.z) * 0.5f};
        const float orientation[4] = {views[0].pose.orientation.x, views[0].pose.orientation.y,
                                      views[0].pose.orientation.z, views[0].pose.orientation.w};
        w->count = uiwindowlayer::HudLayers(g_space, head, orientation, RecenterCount(), hudlayer::CurrentSettings(),
                                            w->quads, w->layers, std::min<uint32_t>(room, 2u));
    } else {
        // Not shown: the band still learns it (it comes back in front when it shows again).
        uiwindowlayer::HudLayers(g_space, nullptr, nullptr, RecenterCount(), hudlayer::CurrentSettings(), nullptr,
                                 nullptr, 0);
    }
    w->play = inPlay && w->count > 0;
    w->menu = shown && screenRoom ? uiwindowlayer::MenuLayer(screenLayer, &w->menuQuad, &w->menuCylinder) : nullptr;
}

// --- end of the VR UI window ---------------------------------------------------------------

// --- The floating UI's screen (FloatingUi.h, docs/FLOATING-UI.md) ---------------------------
// When the game is not shown from the head (a menu, the map, a loading screen, a cutscene, a
// dialogue), its whole image is on a big screen that stays put in the room, placed in front
// of the head when it opens. The runtime draws it as a layer of its own and keeps it still as
// the head moves, which is what makes it readable and comfortable; nothing else is drawn, so
// the room around it is black. no_floating_ui.txt gives the old screen: 1.6 x 0.9 m, 2 m
// ahead of where the headset was centred.

struct FloatingScreen {
    floatui::ScreenSettings settings;
    floatui::Screen screen;
    floatui::Switches switches;
    LARGE_INTEGER last{};
    bool flickerLogged = false;
    uint64_t sizeSaid = 0;  // the image size whose screen size was logged (width << 32 | height)
};
FloatingScreen g_floating;  // XR thread only

// Once a second: no_floating_ui.txt, and the screen's numbers (floating_screen.txt).
void UpdateFloatingUi() {
    static uint64_t lastCheck = 0;
    static FILETIME lastWrite{};
    static bool read = false;
    const uint64_t now = GetTickCount64();
    if (now - lastCheck < 1000) {
        return;
    }
    lastCheck = now;
    const bool on = !switches::SwitchOn(g_exeDir, L"no_floating_ui.txt");
    if (g_floatingUi.exchange(on, std::memory_order_relaxed) != on || !read) {
        Log("floating ui: %s", on ? "ON (no_floating_ui.txt turns it off)"
                                  : "OFF (no_floating_ui.txt): the old screen, the HUD only "
                                    "with hud.txt");
        g_floating.screen = floatui::Screen{};
    }
    hudlayer::SetFloating(on);
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const std::wstring path = g_exeDir + L"floating_screen.txt";
    const bool there =
        GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    if (!read || CompareFileTime(&stamp, &lastWrite) != 0) {
        read = true;
        lastWrite = stamp;
        std::string text;
        if (there) {
            std::ifstream file(path, std::ios::binary);
            text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        }
        g_floating.settings = floatui::Parse(text);
        const floatui::ScreenSettings& s = g_floating.settings;
        const bool curved = s.curve && g_cylinderExtension;
        const floatui::Size wide = floatui::ScreenSize(s, 9.0f / 16.0f);
        Log("floating ui: screen %.2f m wide at %.2f m (%.0f deg for a 16:9 image), %s, %.0f deg below the "
            "eyes, %.0f deg tall at most (max_height); glides back after %.1f s past %.0f deg or %.2f m; "
            "placed again after %.1f s closed (%s)",
            s.width, s.distance, floatui::AcrossDegrees(s, wide, curved),
            s.curve ? (g_cylinderExtension ? "curved" : "flat (no cylinder layers)") : "flat",
            s.drop, s.maxHeight, s.followAfter, s.followAngle, s.followMove, s.reopenGap,
            there ? "floating_screen.txt" : "the defaults");
        g_floating.sizeSaid = 0;  // the image's size line again with the new numbers
    }
}

bool FloatingUiOnHere() { return g_floatingUi.load(std::memory_order_relaxed); }

// flat_ui.txt (xr/FlatUi.h): whether the game waits for the player in play, so the headset shows
// the game's flat image (its UI composited) on the floating screen instead of Jin's eyes. XR
// thread, once a frame, before the views are chosen. The file is read once a second.
bool UpdateFlatUi() {
    static flatui::Config config;
    static flatui::Gate gate;
    static uint64_t lastCheck = 0;
    static bool read = false;
    static std::string lastText;
    const uint64_t now = GetTickCount64();
    if (!read || now - lastCheck >= 1000) {
        lastCheck = now;
        const std::string text = switches::SwitchText(g_exeDir, L"flat_ui.txt");
        if (!read || text != lastText) {
            read = true;
            lastText = text;
            config = flatui::Parse(text);
            Log("flat ui: %s (flat_ui.txt%s)%s", flatui::Name(config.mode),
                text.empty() ? ": no file, the default" : "",
                config.mode == flatui::Mode::Never
                    ? ": the headset never shows the game's flat image in play for a prompt"
                    : config.mode == flatui::Mode::Always
                          ? ": the game's flat image on the floating screen while the game waits, "
                            "or a card is on its HUD"
                          : ": the game's flat image on the floating screen while the game waits for "
                            "the player (a modal screen, a time stop, a prompt stop)");
            if (config.unknown) Log("flat ui: flat_ui.txt has words not understood (auto, always, never)");
        }
    }
    flatui::Inputs in;
    in.play = g_frames[1].slot >= 0 && g_frames[1].view.vr;
    in.modalScreen = gamemenu::ModalScreen();
    in.gameMenu = ingamemenu::GameMenuScreen();
    int menuUp = 0;
    int menuFirst = -1;
    if (in.gameMenu && gamemenu::MenuScreens(&menuUp, &menuFirst)) in.gameMenuScreen = menuFirst;
    in.timeStop = g_promptFrozen.load(std::memory_order_relaxed);
    in.promptStops = promptstop::Standing();
    in.card = hudlayer::CardHeld();
    in.ownMenu = ingamemenu::Shown();
    in.hud = hudlayer::GameHudMode();
    const flatui::Decision d = gate.Update(config.mode, in, now);
    if (d.started) {
        Log("flat ui: SHOWN: the game's flat image on the floating screen (the game waits: %s)",
            flatui::Describe(d.startedBy, in.modalScreen, in.gameMenuScreen).c_str());
    } else if (d.ended) {
        Log("flat ui: hidden: back to Jin's eyes (%s)",
            !in.play ? "out of play" : in.ownMenu ? "the mod's VR menu is up" : "dismissed");
    }
    // A change of what holds it, while it is up (a card after the stop, the stop after the card).
    static uint32_t lastWhy = 0;
    if (d.show && !d.started && d.why != 0 && d.why != lastWhy) {
        Log("flat ui: held by %s", flatui::Describe(d.why, in.modalScreen, in.gameMenuScreen).c_str());
    }
    lastWhy = d.show ? d.why : 0;
    return d.show;
}

// The seamless boot's black (seamless_boot.txt, game/SeamlessBoot.h): one opaque black quad fixed
// to the head, sent instead of the floating screen while the black is held, as the launcher's
// own cover (launcher/PreGameCalibration.cpp): a 16 x 16 swapchain written black once, 20 m
// square at 1 m. Made the first time it is needed; if it cannot be made, the screen is sent as
// before (the vignette's fade still darkens its image).
XrSpace g_viewSpace = XR_NULL_HANDLE;
XrSwapchain g_coverSwapchain = XR_NULL_HANDLE;
bool g_coverTried = false;
constexpr uint32_t kCoverSize = 16;

void DestroyBlackCover() {
    if (g_coverSwapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_coverSwapchain);
        g_coverSwapchain = XR_NULL_HANDLE;
    }
    if (g_viewSpace != XR_NULL_HANDLE) {
        xrDestroySpace(g_viewSpace);
        g_viewSpace = XR_NULL_HANDLE;
    }
    g_coverTried = false;
}

// Each of the swapchain's images cleared to black on a list of its own, waited for (XR thread).
bool WriteCoverBlack() {
    uint32_t count = 0;
    if (XR_FAILED(xrEnumerateSwapchainImages(g_coverSwapchain, 0, &count, nullptr)) || count == 0) {
        return false;
    }
    std::vector<XrSwapchainImageD3D12KHR> images(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    if (XR_FAILED(xrEnumerateSwapchainImages(g_coverSwapchain, count, &count,
                                             reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())))) {
        return false;
    }
    ID3D12DescriptorHeap* heap = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heapDesc.NumDescriptors = 1;
    bool ok = SUCCEEDED(g_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap))) &&
              SUCCEEDED(g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                         IID_PPV_ARGS(&allocator))) &&
              SUCCEEDED(g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
                                                    IID_PPV_ARGS(&list)));
    if (ok) {
        list->Close();
    }
    // Every image once: acquired in turn, cleared, released (XR_KHR_D3D12_enable: acquired and
    // released in RENDER_TARGET, so no transition).
    for (uint32_t i = 0; ok && i < count; ++i) {
        uint32_t index = 0;
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout = XR_INFINITE_DURATION;
        if (XR_FAILED(xrAcquireSwapchainImage(g_coverSwapchain, &acquire, &index))) {
            ok = false;
            break;
        }
        if (XR_FAILED(xrWaitSwapchainImage(g_coverSwapchain, &wait))) {
            ok = false;  // an image whose wait failed is not released
            break;
        }
        D3D12_RENDER_TARGET_VIEW_DESC desc{};
        desc.Format = g_swapchainFormat;
        desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
        g_device->CreateRenderTargetView(images[index].texture, &desc, rtv);
        allocator->Reset();
        list->Reset(allocator, nullptr);
        const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        list->ClearRenderTargetView(rtv, black, 0, nullptr);
        list->Close();
        ID3D12CommandList* lists[] = {list};
        g_queue->ExecuteCommandLists(1, lists);
        ++g_fenceValue;
        g_queue->Signal(g_fence, g_fenceValue);
        g_fence->SetEventOnCompletion(g_fenceValue, g_fenceEvent);
        if (WaitForSingleObject(g_fenceEvent, 2000) != WAIT_OBJECT_0) {
            ok = false;
        }
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_coverSwapchain, &release);
    }
    if (list) list->Release();
    if (allocator) allocator->Release();
    if (heap) heap->Release();
    return ok;
}

// The cover, once (XR thread, between frames' GPU work: the last frame was waited for).
bool MakeBlackCover() {
    if (g_coverTried) {
        return g_coverSwapchain != XR_NULL_HANDLE && g_viewSpace != XR_NULL_HANDLE;
    }
    g_coverTried = true;
    XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    space.poseInReferenceSpace = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
    XrSwapchainCreateInfo chain{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    chain.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    chain.format = static_cast<int64_t>(g_swapchainFormat);
    chain.sampleCount = 1;
    chain.width = kCoverSize;
    chain.height = kCoverSize;
    chain.faceCount = 1;
    chain.arraySize = 1;
    chain.mipCount = 1;
    const char* failed = nullptr;
    if (!g_device || !g_queue || !g_fence || g_swapchainFormat == DXGI_FORMAT_UNKNOWN) {
        failed = "no device yet";
    } else if (XR_FAILED(xrCreateReferenceSpace(g_session, &space, &g_viewSpace))) {
        g_viewSpace = XR_NULL_HANDLE;
        failed = "the VIEW space";
    } else if (XR_FAILED(xrCreateSwapchain(g_session, &chain, &g_coverSwapchain))) {
        g_coverSwapchain = XR_NULL_HANDLE;
        failed = "the swapchain";
    } else if (!WriteCoverBlack()) {
        failed = "writing it black";
    }
    if (failed) {
        Log("seamless: the black quad is NOT available (%s): the floating screen is sent, darkened by the "
            "fade",
            failed);
        if (g_coverSwapchain != XR_NULL_HANDLE) {
            xrDestroySwapchain(g_coverSwapchain);
            g_coverSwapchain = XR_NULL_HANDLE;
        }
        return false;
    }
    layerstall::Chains().Create(layerstall::Chain::Cover);
    Log("seamless: the black quad is ready (16 x 16, fixed to the head, 20 m at 1 m)");
    return true;
}

// The cover's layer for this frame.
const XrCompositionLayerBaseHeader* BlackCoverLayer(XrCompositionLayerQuad* cover) {
    *cover = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    cover->space = g_viewSpace;
    cover->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    cover->subImage.swapchain = g_coverSwapchain;
    cover->subImage.imageRect = {{0, 0}, {static_cast<int32_t>(kCoverSize), static_cast<int32_t>(kCoverSize)}};
    cover->subImage.imageArrayIndex = 0;
    cover->pose = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}};
    cover->size = {20.0f, 20.0f};
    return reinterpret_cast<const XrCompositionLayerBaseHeader*>(cover);
}

// The screen's layer for this frame (show: the game image is not shown from the head). Fills
// one of quad or cylinder and returns it.
const XrCompositionLayerBaseHeader* ScreenLayer(const XrView* views, uint32_t viewCount,
                                                bool show, XrCompositionLayerQuad* quad,
                                                XrCompositionLayerCylinderKHR* cylinder) {
    LARGE_INTEGER now{};
    LARGE_INTEGER frequency{};
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    FloatingScreen& f = g_floating;
    float dt = 0.0f;
    if (f.last.QuadPart != 0) {
        dt = static_cast<float>(static_cast<double>(now.QuadPart - f.last.QuadPart) /
                                static_cast<double>(frequency.QuadPart));
    }
    f.last = now;

    // Which state the player is in, and why, for the log. One line a change, or one line
    // a second while it flickers.
    const floatui::Why why = !show ? floatui::Why::Play
                             : g_screenFromHead ? floatui::Why::Waiting
                                                : g_frames[1].view.why;
    const float before = f.switches.since;
    const floatui::Why was = f.switches.last;
    if (f.switches.Note(why, dt)) {
        if (!f.switches.Flickering()) {
            f.flickerLogged = false;
            Log("floating ui: %s -> %s (after %.1f s)", floatui::WhyName(was),
                floatui::WhyName(why), before);
        } else if (!f.flickerLogged) {
            f.flickerLogged = true;
            Log("floating ui: flickering between play and the screen (%d switches in a "
                "second; now %s)", f.switches.inSecond, floatui::WhyName(why));
        }
    }

    quad->space = g_space;
    quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad->subImage.swapchain = g_eyeSwapchain[1];
    quad->subImage.imageRect.offset = {0, 0};
    quad->subImage.imageRect.extent = {static_cast<int32_t>(g_swapchainWidth),
                                       static_cast<int32_t>(g_swapchainHeight)};
    quad->subImage.imageArrayIndex = 0;
    if (!FloatingUiOnHere() || viewCount < 2) {
        // The old screen, fixed where the headset was centred.
        quad->pose.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
        quad->pose.position = {0.0f, 0.0f, -2.0f};
        quad->size = {1.6f, 0.9f};
        return reinterpret_cast<const XrCompositionLayerBaseHeader*>(quad);
    }

    const float head[3] = {(views[0].pose.position.x + views[1].pose.position.x) * 0.5f,
                           (views[0].pose.position.y + views[1].pose.position.y) * 0.5f,
                           (views[0].pose.position.z + views[1].pose.position.z) * 0.5f};
    const float orientation[4] = {views[0].pose.orientation.x, views[0].pose.orientation.y,
                                  views[0].pose.orientation.z, views[0].pose.orientation.w};
    floatui::Event event =
        f.screen.Update(f.settings, show, head, floatui::Yaw(orientation), dt);
    // vr-ui-layer: with the VR UI window (ui_window.txt), the recenter places the open screen, and
    // the menu's UI on it, in front of the head again (the brief: "re-centred with the existing
    // recenter").
    static uiwindow::RecenterWatch recenter;
    if (recenter.Changed(RecenterCount()) && show && f.screen.open && uiwindowlayer::Enabled()) {
        f.screen.PlaceAt(head, floatui::Yaw(orientation));
        event = floatui::Event::Placed;
        Log("ui window: the recenter placed the floating screen in front again");
    }
    if (event != floatui::Event::None) {
        Log("floating ui: screen %s (%s); placed %d times, glided %d; facing %.0f deg from "
            "(%.2f, %.2f, %.2f)",
            floatui::EventName(event), floatui::WhyName(why), f.screen.placements,
            f.screen.glides, f.screen.yaw / floatui::kDeg, f.screen.origin[0],
            f.screen.origin[1], f.screen.origin[2]);
    }
    const float aspect = floatui::ImageAspect(g_frames[1].width, g_frames[1].height);
    // The screen's size for this image, once per image size (or new numbers): a tall image (an
    // eye's 2688 x 2880) is held to max_height.
    const uint64_t sizeKey = (static_cast<uint64_t>(g_frames[1].width) << 32) | g_frames[1].height;
    if (show && sizeKey != 0 && sizeKey != f.sizeSaid) {
        f.sizeSaid = sizeKey;
        const bool curved = f.settings.curve && g_cylinderExtension;
        const floatui::Size z = floatui::ScreenSize(f.settings, aspect);
        const float across = floatui::AcrossDegrees(f.settings, z, curved);
        Log("floating ui: the image %ux%u on a screen %.2f x %.2f m at %.2f m: %.0f deg across, %.0f deg tall "
            "(%+.0f to %+.0f deg from the eyes' level), %.0f px/deg%s",
            g_frames[1].width, g_frames[1].height, z.width, z.height, f.settings.distance, across,
            floatui::TallDegrees(f.settings, z),
            floatui::TallDegrees(f.settings, z) * 0.5f - f.settings.drop,
            -(floatui::TallDegrees(f.settings, z) * 0.5f + f.settings.drop),
            across > 0.0f ? static_cast<float>(g_frames[1].width) / across : 0.0f,
            z.capped ? " (a tall image: narrower than `width`, held to max_height)" : "");
    }
    if (f.settings.curve && g_cylinderExtension) {
        const floatui::Curved c = floatui::PlaceCurved(f.settings, f.screen, aspect);
        *cylinder = {XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR};
        cylinder->space = g_space;
        cylinder->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        cylinder->subImage = quad->subImage;
        cylinder->pose.position = {c.position[0], c.position[1], c.position[2]};
        cylinder->pose.orientation = {c.orientation[0], c.orientation[1], c.orientation[2],
                                      c.orientation[3]};
        cylinder->radius = c.radius;
        cylinder->centralAngle = c.centralAngle;
        cylinder->aspectRatio = c.aspectRatio;
        return reinterpret_cast<const XrCompositionLayerBaseHeader*>(cylinder);
    }
    const floatui::Flat flat = floatui::PlaceFlat(f.settings, f.screen, aspect);
    quad->pose.position = {flat.position[0], flat.position[1], flat.position[2]};
    quad->pose.orientation = {flat.orientation[0], flat.orientation[1], flat.orientation[2],
                              flat.orientation[3]};
    quad->size = {flat.width, flat.height};
    return reinterpret_cast<const XrCompositionLayerBaseHeader*>(quad);
}

// --- end of the floating UI's screen -------------------------------------------------------

bool CreateSwapchain() {
    uint32_t viewCount = 0;
    if (!Check(xrEnumerateViewConfigurationViews(g_instance, g_system,
                                                 XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
                                                 0, &viewCount, nullptr),
               "xrEnumerateViewConfigurationViews")) {
        return false;
    }
    if (!viewCount) {
        Log("xr: no view configuration views");
        return false;
    }
    std::vector<XrViewConfigurationView> configs(viewCount,
                                                 {XR_TYPE_VIEW_CONFIGURATION_VIEW});
    if (!Check(xrEnumerateViewConfigurationViews(g_instance, g_system,
                                                 XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
                                                 viewCount, &viewCount, configs.data()),
               "xrEnumerateViewConfigurationViews(2)")) {
        return false;
    }
    g_swapchainWidth = configs[0].recommendedImageRectWidth;
    g_swapchainHeight = configs[0].recommendedImageRectHeight;
    // The single flat HUD quad's research (docs/VR-UI-SINGLE-QUAD.md): the runtime's own sizes.
    for (uint32_t i = 0; i < viewCount && i < 2; ++i) {
        Log("xr: view %u: recommended %ux%u (max %ux%u), samples %u (max %u)", i,
            configs[i].recommendedImageRectWidth, configs[i].recommendedImageRectHeight,
            configs[i].maxImageRectWidth, configs[i].maxImageRectHeight,
            configs[i].recommendedSwapchainSampleCount, configs[i].maxSwapchainSampleCount);
    }
    g_recommendedWidth = configs[0].recommendedImageRectWidth;
    g_recommendedHeight = configs[0].recommendedImageRectHeight;
    Log("xr: the runtime's recommended eye %ux%u (most %ux%u)", configs[0].recommendedImageRectWidth,
        configs[0].recommendedImageRectHeight, configs[0].maxImageRectWidth, configs[0].maxImageRectHeight);
    // resolution.txt's record of the headset (docs/HEADSET-RESOLUTION.md).
    headsetres::SetEyeSize(g_swapchainWidth, g_swapchainHeight, g_xrSystemName, g_xrRuntimeName);

    uint32_t formatCount = 0;
    if (!Check(xrEnumerateSwapchainFormats(g_session, 0, &formatCount, nullptr),
               "xrEnumerateSwapchainFormats")) {
        return false;
    }
    std::vector<int64_t> formats(formatCount);
    if (!Check(xrEnumerateSwapchainFormats(g_session, formatCount, &formatCount, formats.data()),
               "xrEnumerateSwapchainFormats(2)")) {
        return false;
    }
    int64_t chosen = formats.empty() ? static_cast<int64_t>(DXGI_FORMAT_R8G8B8A8_UNORM)
                                     : formats[0];
    for (const int64_t format : formats) {
        if (format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || format == DXGI_FORMAT_R8G8B8A8_UNORM ||
            format == DXGI_FORMAT_B8G8R8A8_UNORM) {
            chosen = format;
            break;
        }
    }
    g_swapchainFormat = static_cast<DXGI_FORMAT>(chosen);
    // No pipelines here: they are made one at a time after the headset's first frames
    // (MakePipelines). In safe mode only the blit.
    CreateBlitRoot();
    Log("xr: creating the swapchains (%ux%u)", g_swapchainWidth, g_swapchainHeight);
    g_eyeKeeper.Forget();  // new images: nothing drawn in them yet

    XrSwapchainCreateInfo createInfo{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    createInfo.usageFlags =
        XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT;
    createInfo.format = chosen;
    createInfo.sampleCount = 1;
    createInfo.width = g_swapchainWidth;
    createInfo.height = g_swapchainHeight;
    createInfo.faceCount = 1;
    createInfo.arraySize = 1;
    createInfo.mipCount = 1;
    UINT totalImages = 0;
    for (int eye = 0; eye < 2; ++eye) {
        if (!Check(xrCreateSwapchain(g_session, &createInfo, &g_eyeSwapchain[eye]),
                   "xrCreateSwapchain")) {
            return false;
        }
        uint32_t imageCount = 0;
        if (!Check(xrEnumerateSwapchainImages(g_eyeSwapchain[eye], 0, &imageCount, nullptr),
                   "xrEnumerateSwapchainImages")) {
            return false;
        }
        g_eyeImages[eye].assign(imageCount, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        if (!Check(xrEnumerateSwapchainImages(
                       g_eyeSwapchain[eye], imageCount, &imageCount,
                       reinterpret_cast<XrSwapchainImageBaseHeader*>(g_eyeImages[eye].data())),
                   "xrEnumerateSwapchainImages(2)")) {
            return false;
        }
        g_rtvFirst[eye] = totalImages;
        totalImages += imageCount;
    }

    g_allocator = nullptr;
    g_list = nullptr;
    g_fence = nullptr;
    g_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_fenceEvent ||
        FAILED(g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                               IID_PPV_ARGS(&g_allocator))) ||
        FAILED(g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_allocator,
                                           nullptr, IID_PPV_ARGS(&g_list))) ||
        FAILED(g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)))) {
        Log("xr: D3D12 command objects failed");
        return false;
    }
    g_list->Close();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heapDesc.NumDescriptors = totalImages;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    if (FAILED(g_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_rtvHeap)))) {
        Log("xr: RTV heap creation failed");
        return false;
    }
    g_rtvSize = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (int eye = 0; eye < 2; ++eye) {
        for (const XrSwapchainImageD3D12KHR& image : g_eyeImages[eye]) {
            D3D12_RENDER_TARGET_VIEW_DESC desc{};
            desc.Format = g_swapchainFormat;
            desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
            g_device->CreateRenderTargetView(image.texture, &desc, rtv);
            rtv.ptr += g_rtvSize;
        }
    }

    Log("xr: swapchains 2x %ux%u format=%d images=%zu/%zu", g_swapchainWidth,
        g_swapchainHeight, static_cast<int>(g_swapchainFormat), g_eyeImages[0].size(),
        g_eyeImages[1].size());

    // Each row of a texture copied into a buffer starts on a 256-byte line. The width times
    // 4 is not always one (it was for 2688, not for every headset), and a copy with a
    // wrong pitch is undefined: it can lose the device on the first frame.
    g_readbackPitch = crash::AlignedPitch(g_swapchainWidth, 4);
    g_readbackSize = static_cast<uint64_t>(g_readbackPitch) * g_swapchainHeight;
    D3D12_RESOURCE_DESC bufferDesc{};
    bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bufferDesc.Width = g_readbackSize;
    bufferDesc.Height = 1;
    bufferDesc.DepthOrArraySize = 1;
    bufferDesc.MipLevels = 1;
    bufferDesc.Format = DXGI_FORMAT_UNKNOWN;
    bufferDesc.SampleDesc = {1, 0};
    bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES readbackHeap{};
    readbackHeap.Type = D3D12_HEAP_TYPE_READBACK;
    readbackHeap.CreationNodeMask = 1;
    readbackHeap.VisibleNodeMask = 1;
    const bool fourBytes = g_swapchainFormat == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                           g_swapchainFormat == DXGI_FORMAT_R8G8B8A8_UNORM ||
                           g_swapchainFormat == DXGI_FORMAT_B8G8R8A8_UNORM;
    // The browser preview (docs/XR-PIPELINE.md) is a developer's tool: both whole eye images copied
    // to the CPU every 45 headset frames, 62 MB at 2688 x 2880, on the queue the headset draws on.
    // Every player paid for it until 2026-12-28; now only with xr_preview.txt (read here). The
    // letterbox test on the same copy has never been true (WritePreviewBmp: at most a quarter of a
    // row's pixels are counted and three quarters asked for; no log has its line), so nothing in
    // play is lost with it.
    const bool preview = fourBytes && switches::SwitchOn(g_exeDir, L"xr_preview.txt");
    Log("xr: the browser preview: %s", preview ? "ON (xr_preview.txt): both eyes read back every 45 drawn frames"
                                               : "off (no xr_preview.txt): nothing of the eyes is read back");
    for (int eye = 0; eye < 2 && preview; ++eye) {
        if (FAILED(g_device->CreateCommittedResource(
                &readbackHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc,
                D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&g_readback[eye])))) {
            Log("xr: readback buffer %d creation failed (browser preview disabled)", eye);
            g_readback[eye] = nullptr;
        }
    }
    // The HUD in VR has a pipeline too: it is made with the overlays (MakePipelines).
    // The VR main menu's realm and panel (xr/MainMenuXr.h): made when first needed.
    mainmenuxr::Init(g_device, g_queue, g_session, g_swapchainFormat, g_swapchainWidth, g_swapchainHeight, g_exeDir);
    // xr_capture.txt (xr/XrCapture.h, docs/XR-CAPTURE.md): the headset's view for recordings.
    xrcapture::Init(g_device, g_queue, g_swapchainFormat, g_swapchainWidth, g_swapchainHeight, g_exeDir);
    // The in-game VR menu on the menu button (game/InGameMenu.h, menu_button.txt), and its
    // Settings page: the mod's in-VR switches.
    ingamemenu::Setup(g_exeDir);
    ingamemenu::AddPage(ingamemenu::kPageSettings, InGameSettingsPage, InGameSettingsRow);
    return true;
}

// The browser preview's BMP goes to the disk on a thread of its own (it was written, and
// flushed through, on the XR thread every 45 frames). Only the newest one waits; an older one
// not yet written is dropped.
void SavePreviewLater(std::vector<uint8_t> bytes) {
    static std::mutex mutex;
    static std::condition_variable wake;
    static std::vector<uint8_t> pending;
    static bool waiting = false;
    static bool started = false;
    {
        std::lock_guard lock(mutex);
        pending.swap(bytes);
        waiting = true;
        if (!started) {
            started = true;
            std::thread([] {
                std::vector<uint8_t> mine;
                for (;;) {
                    {
                        std::unique_lock lock(mutex);
                        wake.wait(lock, [] { return waiting; });
                        mine.swap(pending);
                        waiting = false;
                    }
                    wchar_t temp[MAX_PATH]{};
                    if (mine.empty() || !GetTempPathW(MAX_PATH, temp)) {
                        continue;
                    }
                    const std::wstring dir = std::wstring(temp) + L"tsushimavr";
                    CreateDirectoryW(dir.c_str(), nullptr);
                    const std::wstring path = dir + L"\\xr_preview.bmp";
                    const std::wstring tempPath = dir + L"\\xr_preview.tmp";
                    {
                        std::ofstream file(tempPath, std::ios::binary);
                        if (!file) {
                            continue;
                        }
                        file.write(reinterpret_cast<const char*>(mine.data()),
                                   static_cast<std::streamsize>(mine.size()));
                    }
                    MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
                }
            }).detach();
        }
    }
    wake.notify_one();
}

void WritePreviewBmp(const uint8_t* left, const uint8_t* right, uint32_t width,
                     uint32_t height, uint32_t pitch) {
    // Letterbox detection: a cinematic has near-black bands across the top and
    // bottom of the game image. Check the full-resolution source before scaling.
    if (left) {
        const uint32_t topEnd = height / 12;
        const uint32_t bottomStart = height - height / 12;
        auto darkRow = [&](uint32_t y) {
            uint32_t dark = 0;
            const uint8_t* row = left + static_cast<size_t>(y) * pitch;
            for (uint32_t x = 0; x < width; x += 4) {
                if (row[x * 4] < 12 && row[x * 4 + 1] < 12 && row[x * 4 + 2] < 12) {
                    ++dark;
                }
            }
            return dark * 4 >= width * 3;
        };
        uint32_t topDark = 0;
        uint32_t bottomDark = 0;
        for (uint32_t y = 0; y < topEnd; ++y) {
            if (darkRow(y)) ++topDark;
        }
        for (uint32_t y = bottomStart; y < height; ++y) {
            if (darkRow(y)) ++bottomDark;
        }
        const bool letterbox = topDark > topEnd / 2 && bottomDark > (height - bottomStart) / 2;
        if (letterbox != g_letterbox.load(std::memory_order_relaxed)) {
            g_letterbox.store(letterbox, std::memory_order_relaxed);
            Log("xr: letterbox %s", letterbox ? "ON" : "OFF");
        }
    }

    if (left && right) {
        uint32_t maxDiff = 0;
        for (uint32_t y = 0; y < height; y += 32) {
            const uint8_t* l = left + static_cast<size_t>(y) * pitch;
            const uint8_t* r = right + static_cast<size_t>(y) * pitch;
            for (uint32_t x = 0; x < width; x += 32) {
                const uint32_t d = std::abs(l[x * 4] - r[x * 4]) +
                                   std::abs(l[x * 4 + 1] - r[x * 4 + 1]) +
                                   std::abs(l[x * 4 + 2] - r[x * 4 + 2]);
                if (d > maxDiff) {
                    maxDiff = d;
                }
            }
        }
        static uint64_t lastDiffLog = 0;
        const uint64_t now = GetTickCount64();
        if (now - lastDiffLog >= 1000) {
            lastDiffLog = now;
            Log("xr: eye diff max=%u", maxDiff);
        }
    }

    constexpr uint32_t kScale = 8;
    const uint32_t outWidth = width / kScale;
    const uint32_t outHeight = height / kScale;
    const uint32_t combinedWidth = outWidth * 2;
    const uint32_t rowBytes = combinedWidth * 3;
    const uint32_t padding = (4 - (rowBytes % 4)) % 4;
    const uint32_t stride = rowBytes + padding;
    const uint32_t imageSize = stride * outHeight;

    uint8_t header[54]{};
    header[0] = 'B';
    header[1] = 'M';
    const uint32_t fileSize = 54 + imageSize;
    std::memcpy(header + 2, &fileSize, 4);
    const uint32_t offset = 54;
    std::memcpy(header + 10, &offset, 4);
    const uint32_t dibSize = 40;
    std::memcpy(header + 14, &dibSize, 4);
    const int32_t signedWidth = static_cast<int32_t>(combinedWidth);
    std::memcpy(header + 18, &signedWidth, 4);
    const int32_t signedHeight = static_cast<int32_t>(outHeight);
    std::memcpy(header + 22, &signedHeight, 4);
    const uint16_t planes = 1;
    std::memcpy(header + 26, &planes, 2);
    const uint16_t bpp = 24;
    std::memcpy(header + 28, &bpp, 2);
    std::memcpy(header + 34, &imageSize, 4);

    // Built here, written to the disk on a thread of its own (SavePreviewLater).
    std::vector<uint8_t> bytes;
    bytes.reserve(sizeof(header) + imageSize);
    bytes.insert(bytes.end(), header, header + sizeof(header));
    std::vector<uint8_t> row(stride, 0);
    for (int y = static_cast<int>(outHeight) - 1; y >= 0; --y) {
        const size_t sourceRow = static_cast<size_t>(y * kScale);
        for (uint32_t x = 0; x < outWidth; ++x) {
            const size_t index = sourceRow * pitch + static_cast<size_t>(x * kScale) * 4;
            const uint8_t* l = left + index;
            row[x * 3 + 0] = l[2];
            row[x * 3 + 1] = l[1];
            row[x * 3 + 2] = l[0];
            if (right) {
                const uint8_t* r = right + index;
                row[(outWidth + x) * 3 + 0] = r[2];
                row[(outWidth + x) * 3 + 1] = r[1];
                row[(outWidth + x) * 3 + 2] = r[0];
            }
        }
        bytes.insert(bytes.end(), row.begin(), row.end());
    }
    SavePreviewLater(std::move(bytes));
}

void CapturePreview(ID3D12Resource* const textures[2]) {
    if (!g_readback[0]) {
        return;
    }
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

    for (int eye = 0; eye < 2; ++eye) {
        if (!g_readback[eye]) {
            continue;
        }
        barrier.Transition.pResource = textures[eye];
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        g_list->ResourceBarrier(1, &barrier);
        D3D12_TEXTURE_COPY_LOCATION source{};
        source.pResource = textures[eye];
        source.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        source.SubresourceIndex = 0;
        D3D12_TEXTURE_COPY_LOCATION destination{};
        destination.pResource = g_readback[eye];
        destination.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        destination.PlacedFootprint.Footprint.Format = g_swapchainFormat;
        destination.PlacedFootprint.Footprint.Width = g_swapchainWidth;
        destination.PlacedFootprint.Footprint.Height = g_swapchainHeight;
        destination.PlacedFootprint.Footprint.Depth = 1;
        destination.PlacedFootprint.Footprint.RowPitch = g_readbackPitch;
        g_list->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        g_list->ResourceBarrier(1, &barrier);
    }
}

// The game's UI in the eyes out of a fight (xr/WorldUi.h): its share this frame, 0 to 1. The
// fight is the game's flag on Jin or the census (an enemy within fight_radius, or attacking),
// looked at 5 times a second; the share eases over prompts_ease. Logs each change.
float WorldUiShare() {
    static worldui::FightHold hold;
    static worldui::Ease ease;
    static LARGE_INTEGER last{};
    static uint64_t lastLook = 0;
    static worldui::Signs signs;
    static int said = -1;
    LARGE_INTEGER now{}, frequency{};
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    float dt = last.QuadPart ? static_cast<float>(static_cast<double>(now.QuadPart - last.QuadPart) /
                                                  static_cast<double>(frequency.QuadPart))
                             : 0.0f;
    last = now;
    if (dt > 0.25f) dt = 0.25f;  // a stall is not a fade
    const hud::Settings& settings = hudlayer::CurrentSettings();
    const uint64_t tick = GetTickCount64();
    if (settings.prompts && settings.fightClean && tick - lastLook >= 200) {
        lastLook = tick;
        signs = worldui::Signs{};
        signs.gameFlag = roommove::GameFight();
        debugtools::NearFoe foes[24];
        int everyone = 0;
        const int n = debugtools::NearFoes(foes, 24, &everyone);
        for (int i = 0; i < n; ++i) {
            const float metres = std::hypot(foes[i].dx, foes[i].dy) / 100.0f;
            if (signs.nearest < 0.0f || metres < signs.nearest) signs.nearest = metres;
            signs.attacking += foes[i].attacking ? 1 : 0;
        }
    }
    const bool fightNow = settings.fightClean && worldui::FightNow(signs, settings.fightRadius);
    const bool fight = hold.Update(fightNow, dt);
    hudlayer::SetFight(fight);  // vr_ui.txt: the HUD's anchor holds still in a fight
    // game_hud.txt off (xr/GameHud.h): none of the game's UI in the eyes, fight or not.
    const bool eyesShown = gamehud::EyesShown(hudlayer::GameHudMode());
    const bool want = eyesShown && worldui::Wanted(settings.prompts, settings.fightClean, fight);
    const float share = ease.Update(want, dt, settings.promptsEase);
    const int state = !eyesShown ? 3 : !settings.prompts ? 0 : fight ? 1 : 2;
    if (state != said) {
        said = state;
        if (state == 3) {
            Log("world ui: the eyes keep the world without the game's UI (game_hud.txt off)");
        } else if (state == 0) {
            Log("world ui: the eyes keep the world without the game's UI (prompts = 0 in hud.txt)");
        } else if (state == 1) {
            Log("world ui: a FIGHT (the game's flag %d, nearest census enemy %.1f m, %d attacking): "
                "the eyes go back to the world without the UI (no glints)",
                signs.gameFlag ? 1 : 0, signs.nearest, signs.attacking);
        } else {
            Log("world ui: no fight: the game's prompts and markers in the eyes again (over the "
                "middle; the HUD's parts stay on the quads), eased over %.2f s",
                settings.promptsEase);
        }
    }
    return share;
}

// The calibration prompt's panel is up in the eyes (DrawCalibrationPrompt's own test).
bool CalibrationPromptUp() {
    std::lock_guard lock(g_promptMutex);
    return g_promptTick && GetTickCount64() - g_promptTick <= 500 && g_promptView.visible && g_promptView.alpha > 0.0f;
}

// What this headset frame would show (xr/EyeRedraw.h): the two game images, and what moves over
// them by itself. `still` is false while anything is up that follows the hands, a clock of its own
// or a recording; those frames are drawn as they always were.
eyeredraw::Picture EyePicture(float uiShare, const comfort::Shape& vignetteShape) {
    eyeredraw::Picture p;
    p.chain = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(g_eyeSwapchain[0]));
    const bool eyes = g_frames[1].slot >= 0 && g_frames[1].view.vr && !g_screenFromHead && g_blitPso && g_srvHeap;
    for (int eye = 0; eye < 2; ++eye) p.image[eye] = g_frames[eye].slot >= 0 ? g_frames[eye].sequence : 0;
    float ringFill = 0.0f, ringAlpha = 0.0f;
    bool skipping = false;
    p.still = eyes && !g_reproject && !PanelMode() && !ProjectionTest() && !ProjectionSliceOne() && !DebugOverlay() &&
              !fsrfg::ShowingMade(0) && !fsrfg::ShowingMade(1) && !gamefg::Active() && !(g_vrMenu.alpha() > 0.0f) &&
              !CalibrationPromptUp() && !cutsceneskip::Ring(&ringFill, &ringAlpha, &skipping) &&
              !xrcapture::Active() && !hudlayer::Lingering() &&
              uiwindowlayer::CurrentMode() == uiwindow::Mode::Hidden;
    // Every member after `draw` is a float (comfort::Shape): no padding in between.
    static_assert((sizeof(comfort::Shape) - offsetof(comfort::Shape, innerTan)) % sizeof(float) == 0);
    p.moving = eyeredraw::HashFloats(&uiShare, 1);
    if (vignetteShape.draw) {
        p.moving = eyeredraw::HashFloats(
            &vignetteShape.innerTan,
            (sizeof(comfort::Shape) - offsetof(comfort::Shape, innerTan)) / sizeof(float), p.moving);
    }
    return p;
}

// eye_redraw.txt, once a second, and the 10 s line of what the keeper did.
void EyeRedrawTick() {
    static uint64_t nextRead = 0, since = 0;
    static int said = -1;
    const uint64_t now = GetTickCount64();
    if (now >= nextRead) {
        nextRead = now + 1000;
        const bool on = eyeredraw::KeepsFromText(switches::SwitchText(g_exeDir, eyeredraw::kSwitchFile));
        g_eyeKeeper.SetOn(on);
        if (said != (on ? 1 : 0)) {
            said = on ? 1 : 0;
            Log("xr eyes: %s", on ? "drawn again only when their picture changed (eye_redraw.txt `always` draws every "
                                    "headset frame); every frame is still sent"
                                  : "drawn every headset frame (eye_redraw.txt)");
        }
    }
    if (!since) since = now;
    if (now - since < 10000) return;
    uint64_t counts[eyeredraw::kWhys];
    g_eyeKeeper.Take(counts);
    char text[400];
    eyeredraw::Describe(counts, static_cast<double>(now - since) / 1000.0, text, sizeof(text));
    since = now;
    Log("xr eyes: 10 s: %s", text);
}

bool RenderTestPattern(const XrView* views, uint32_t viewCount) {
    if (g_eyeSwapchain[0] == XR_NULL_HANDLE || g_eyeSwapchain[1] == XR_NULL_HANDLE ||
        !g_list) {
        return false;
    }
    MakePipelines();  // before the images are taken: it may take a while
    const float uiShare = WorldUiShare();  // the game's UI in the eyes, out of a fight
    g_worldUiShare = uiShare;
    const comfort::Shape vignetteShape = VignetteShape();  // one for both eyes
    EyeRedrawTick();
    const eyeredraw::Picture picture = EyePicture(uiShare, vignetteShape);
    if (g_eyeKeeper.Ask(picture, GetTickCount64()) == eyeredraw::Why::Keep) {
        // The images drawn before are the picture still: they are sent again (OpenXR takes a
        // swapchain's last released image), and so is the HUD's.
        hudlayer::Keep();
        return true;
    }
    g_eyeKeeper.Forget();  // until this one is drawn and released
    xrcapture::BeginFrame();  // xr_capture.txt: whether this frame is recorded
    StageClock clock;
    uint32_t imageIndex[2] = {0, 0};
    for (int eye = 0; eye < 2; ++eye) {
        g_eyeImageIndex[eye] = -1;
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout = XR_INFINITE_DURATION;
        const XrResult acquired =
            xrAcquireSwapchainImage(g_eyeSwapchain[eye], &acquire, &imageIndex[eye]);
        const XrResult waited = XR_SUCCEEDED(acquired)
                                    ? xrWaitSwapchainImage(g_eyeSwapchain[eye], &wait)
                                    : acquired;
        if (XR_SUCCEEDED(waited)) g_eyeImageIndex[eye] = static_cast<int>(imageIndex[eye]);
        if (XR_FAILED(waited)) {
            static bool logged = false;
            if (!logged) {
                logged = true;
                Log("xr: eye %d image unavailable (acquire=%d wait=%d)", eye,
                    static_cast<int>(acquired), static_cast<int>(waited));
            }
            // Hand back the left image if only the right one failed. An image whose
            // wait failed must not be released.
            if (eye == 1) {
                XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                xrReleaseSwapchainImage(g_eyeSwapchain[0], &release);
                layerstall::Chains().Release(layerstall::Chain::Eyes);
            }
            return false;
        }
        layerstall::Chains().Acquire(layerstall::Chain::Eyes);
    }
    ID3D12Resource* const targets[2] = {g_eyeImages[0][imageIndex[0]].texture,
                                        g_eyeImages[1][imageIndex[1]].texture};
    clock.Lap(looptiming::Stage::Images);

    g_allocator->Reset();
    g_list->Reset(g_allocator, nullptr);
    const int timed = frametime::Begin(frametime::Work::Eyes, g_queue, g_list);  // docs/FRAME-TIME.md

    // Build the proxy pipeline on the XR render thread so Initialize() and Draw()
    // share one thread; the game present thread only feeds the swapchain copies.
    static bool proxyInitialized = false;
    static uint64_t proxyLastAttempt = 0;
    if (!proxyInitialized && !crash::SafeMode() && g_swapchainFormat != DXGI_FORMAT_UNKNOWN &&
        proxyrender::Enabled(g_exeDir)) {
        const uint64_t now = GetTickCount64();
        if (now - proxyLastAttempt >= 5000) {
            proxyLastAttempt = now;
            proxyInitialized = proxyrender::Initialize(g_device, g_swapchainFormat, g_exeDir);
        }
    }

    // XR_KHR_D3D12_enable: colour images are acquired in RENDER_TARGET and must be
    // released in RENDER_TARGET, so drawing needs no transition. (Claiming COMMON
    // here, as this code used to, is undefined behaviour.)
    D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(g_swapchainWidth),
                            static_cast<float>(g_swapchainHeight), 0.0f, 1.0f};
    D3D12_RECT scissor{0, 0, static_cast<LONG>(g_swapchainWidth),
                       static_cast<LONG>(g_swapchainHeight)};
    g_list->RSSetViewports(1, &viewport);
    g_list->RSSetScissorRects(1, &scissor);

    const bool haveGame = g_frames[1].slot >= 0 && g_blitPso && g_srvHeap;
    g_gameImageDrawn = g_gameImageDrawn || haveGame;
    // The debug lines have a blit of their own (debug_overlay.txt, made when first asked for).
    ID3D12PipelineState* const blit = DebugOverlay() && g_blitDebugPso ? g_blitDebugPso : g_blitPso;
    // upscale.txt's sharpening (render/Upscale.h): the game's image through RCAS, each eye's on
    // its own (no history), in place of the plain blit. Not with the debug lines (their b2).
    upscale::Poll();
    const float sharpen = upscale::Current().sharpen;
    ID3D12PipelineState* const sharpBlit =
        sharpen > 0.0f && blit == g_blitPso && g_blitSharpPso ? g_blitSharpPso : nullptr;
    const bool stereo = ShowingPair();
    const bool panel = PanelMode() && haveGame;
    // Native stereo: each eye is warped from the one middle image (its views were moved to the
    // eyes by the caller), so the overlays take this eye's view too.
    const bool reproject = g_reproject && haveGame && !panel;  // bound by the caller
    const bool perEye = stereo || reproject;
    // The title's background in the Legends red (title_background.txt): while the title world
    // is loaded, the game's image is drawn again through the grade (render/TitleGrade.h). The
    // title is never shown from the head; the image is on the floating screen.
    const bool titleGrade = haveGame && !perEye && titlegrade::Ready() &&
                            titlebg::GradeNow(g_frames[1].view.vr);
    // fsr_framegen.txt (render/FsrFrameGenGame.h): a new pair's made frames, before the eyes.
    if (haveGame && stereo && !reproject && !panel) fsrfg::Record(g_list);
    for (uint32_t eye = 0; eye < 2; ++eye) {
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += static_cast<SIZE_T>(g_rtvFirst[eye] + imageIndex[eye]) * g_rtvSize;
        const float clearColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        if (ProjectionTest()) {
            const float testColor[4] = {eye == 0 ? 1.0f : 0.0f, 0.0f,
                                        eye == 0 ? 0.0f : 1.0f, 1.0f};
            g_list->ClearRenderTargetView(rtv, testColor, 0, nullptr);
            continue;
        }
        g_list->ClearRenderTargetView(rtv, clearColor, 0, nullptr);
        if (panel) {
            const float background[4] = {0.02f, 0.02f, 0.03f, 1.0f};
            g_list->ClearRenderTargetView(rtv, background, 0, nullptr);
            g_list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
            const float yaw = xr::HeadYawDegrees();
            const float pitch = xr::HeadPitchDegrees();
            const float panelWidth = g_swapchainWidth * 0.62f;
            const float panelHeight = g_swapchainHeight * 0.62f;
            float left = (g_swapchainWidth - panelWidth) * 0.5f + yaw * 18.0f;
            float top = (g_swapchainHeight - panelHeight) * 0.5f - pitch * 18.0f;
            left = left < 0.0f ? 0.0f : (left > g_swapchainWidth - panelWidth
                                              ? g_swapchainWidth - panelWidth
                                              : left);
            top = top < 0.0f ? 0.0f : (top > g_swapchainHeight - panelHeight
                                            ? g_swapchainHeight - panelHeight
                                            : top);
            D3D12_VIEWPORT panelViewport{left, top, panelWidth, panelHeight, 0.0f, 1.0f};
            g_list->RSSetViewports(1, &panelViewport);
            D3D12_GPU_DESCRIPTOR_HANDLE srv = g_srvHeap->GetGPUDescriptorHandleForHeapStart();
            srv.ptr += static_cast<UINT64>(g_frames[stereo ? eye : 1].slot) * g_srvSize;
            g_list->SetGraphicsRootSignature(g_rootSignature);
            ID3D12DescriptorHeap* heaps[] = {g_srvHeap};
            g_list->SetDescriptorHeaps(1, heaps);
            g_list->SetGraphicsRootDescriptorTable(0, srv);
            g_list->SetPipelineState(blit);
            g_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            SetOverlayConstants(views[stereo ? eye : 1], false);
            g_list->DrawInstanced(3, 1, 0, 0);
            g_list->RSSetViewports(1, &viewport);
            continue;
        }
        g_list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        if (haveGame) {
            D3D12_GPU_DESCRIPTOR_HANDLE srv = g_srvHeap->GetGPUDescriptorHandleForHeapStart();
            srv.ptr += static_cast<UINT64>(g_frames[stereo ? eye : 1].slot) * g_srvSize;
            // On the floating screen, an image rendered from the head (flat_ui.txt, or a game
            // menu screen in play): the slot holds the world without the UI (CleanWorld), so the
            // UI target from after the UI pass is shown instead, as the flat window shows it.
            const capture::Frame& screenFrame = g_frames[stereo ? eye : 1];
            const bool afterUiImage = g_screenFromHead && !reproject && screenFrame.clean &&
                                      screenFrame.beforeUi;
            if (afterUiImage) {
                srv.ptr += static_cast<UINT64>(2 * capture::kSlots) * g_srvSize;
            }
            const XrView& overlayView = views[perEye ? eye : 1];
            // fsr_framegen.txt: this frame shows the eye's made frame (its own heap and view).
            ID3D12DescriptorHeap* blitHeap = g_srvHeap;
            bool madeShown = false;  // this eye shows its made frame (fix/fg-pingpong-all: its overlays held)
            if (!reproject && stereo && !g_screenFromHead) {
                ID3D12DescriptorHeap* madeHeap = nullptr;
                D3D12_GPU_DESCRIPTOR_HANDLE madeSrv{};
                if (fsrfg::Shown(static_cast<int>(eye), &madeHeap, &madeSrv)) {
                    blitHeap = madeHeap;
                    srv = madeSrv;
                    madeShown = true;
                }
            }
            if (reproject) {
                // The middle image and its depth, moved to this eye (shaders/stereo_reproject.hlsl).
                const capture::Frame& middle = g_frames[1];
                stereoreproject::Draw(
                    g_list, rtv, g_swapchainWidth, g_swapchainHeight,
                    nativestereo::MakeConstants(static_cast<int>(eye), xr::HalfIpdMetres(),
                                                middle.view.tanH, middle.width, middle.height,
                                                g_reprojectSettings,
                                                nativestereo::NearCmOr(middle.view.nearCm)));
                g_list->RSSetViewports(1, &viewport);
                g_list->RSSetScissorRects(1, &scissor);
            }
            g_list->SetGraphicsRootSignature(g_rootSignature);
            ID3D12DescriptorHeap* heaps[] = {blitHeap};
            g_list->SetDescriptorHeaps(1, heaps);
            g_list->SetGraphicsRootDescriptorTable(0, srv);
            g_list->SetPipelineState(sharpBlit && !reproject ? sharpBlit : blit);
            g_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            SetOverlayConstants(overlayView, false);
            if (sharpBlit && !reproject) {
                const capture::Frame& shownFrame = g_frames[stereo ? eye : 1];
                const upscale::SharpConstants sharp =
                    upscale::Constants(sharpen, shownFrame.width, shownFrame.height);
                g_list->SetGraphicsRoot32BitConstants(2, 16, sharp.values, 0);
            }
            if (!reproject) {
                g_list->DrawInstanced(3, 1, 0, 0);
            }
            if (blit == g_blitDebugPso) {
            float lowerBody[16]{};
            FillBody(overlayView, lowerBody, 1);
            g_list->SetGraphicsRoot32BitConstants(2, 16, lowerBody, 0);
            g_list->DrawInstanced(3, 1, 0, 0);
            float equipmentBody[16]{};
            FillBody(overlayView, equipmentBody, 2);
            g_list->SetGraphicsRoot32BitConstants(2, 16, equipmentBody, 0);
            g_list->DrawInstanced(3, 1, 0, 0);
            }
            if (titleGrade) {
                // Over the blit's pixels, the same image graded; the root signature is the
                // grade's from here on (what follows sets its own).
                titlegrade::Draw(g_list, srv, titlebg::Constants());
            }
            // The proxy body is first-person content: it is only correct when the
            // game image is submitted through the projection layer. Inside the
            // world-pinned quad it would be projected with the headset frustum
            // onto a narrow virtual screen (the "pancake" look), so skip it there.
            if (proxyInitialized && proxyrender::Enabled(g_exeDir) && g_frames[1].view.vr &&
                !g_screenFromHead) {
                const XrPosef& proxyPose = overlayView.pose;
                const float proxyPosition[3] = {proxyPose.position.x, proxyPose.position.y,
                                                proxyPose.position.z};
                const float proxyOrientation[4] = {
                    proxyPose.orientation.x, proxyPose.orientation.y,
                    proxyPose.orientation.z, proxyPose.orientation.w};
                // Absolute body feet in stage metres, driven by the game camera
                // through the frozen registration (not by the live HMD position).
                float bodyAnchor[3]{};
                const bool haveAnchor = proxy::BodyOriginStage(bodyAnchor);
                proxyrender::Draw(g_list, proxyPosition, proxyOrientation,
                                  std::tan(overlayView.fov.angleLeft),
                                  std::tan(overlayView.fov.angleRight),
                                  std::tan(overlayView.fov.angleDown),
                                  std::tan(overlayView.fov.angleUp), g_swapchainWidth,
                                  g_swapchainHeight, haveAnchor ? bodyAnchor : nullptr);
            }
            // Last, over everything. It belongs to the image that is shown in this eye: over a made
            // frame, halfway between the eye's two real images, as the made frame's world
            // (render/FgOverlayHold.h; before, the newer image's: half a step ahead, back and forth).
            fgoverlay::Shift madeShift;
            const capture::RenderedView& shown =
                OverlayView(eye, madeShown, g_frames[stereo ? eye : 1].view, &madeShift);
            // Not on the floating screen (flat_ui.txt, a game menu screen in play): the head's
            // overlays belong to Jin's eyes, and the image already has the game's UI.
            if (shown.vr && !g_screenFromHead) {
                // Kanashibari's Shura realm first (render/RealmMath.h): the world in ink and the bound
                // red under every other overlay, so the highlights, gadgets, sparks and fire stay
                // bright over it. The marks are cut with this eye's game depth where it is copied
                // (game_depth.txt), as the gadget meshes are.
                if (shown.realm.strength > 0.0f && realm::Ready()) {
                    const capture::Frame& realmFrame = g_frames[stereo ? eye : 1];
                    const gamedepth::FileSettings realmDepth = maindepth::GameDepth();
                    realm::DepthInput realmDepthInput;
                    realmDepthInput.texture = realmDepth.depth.on && realmFrame.depth && !g_reproject
                                                  ? capture::SlotDepth(realmFrame.slot)
                                                  : nullptr;
                    const gamedepth::Params realmParams = gamedepth::ParamsFor(realmDepth.depth);
                    realmDepthInput.params[0] = realmParams.x;
                    realmDepthInput.params[1] = realmParams.y;
                    realmDepthInput.params[2] = realmParams.z;
                    realmDepthInput.params[3] = realmParams.w;
                    const realm::Drawn realmDrawn =
                        realm::Draw(g_list, shown.realm, rtv, g_swapchainWidth, g_swapchainHeight,
                                    realmDepthInput.texture ? &realmDepthInput : nullptr);
                    NoteRealm(realmDrawn, madeShown);
                }
                NoteHighlight(shown.scabbard);
                // Each glow in its own box (render/Highlight.h DrawBoxed; fix/ki-marks): one was a pass
                // over the whole eye, so eight Ki marks were eight passes in each eye, every frame.
                const uint32_t glowW = g_swapchainWidth, glowH = g_swapchainHeight;
                highlight::DrawBoxed(g_list, shown.scabbard, glowW, glowH);
                highlight::DrawBoxed(g_list, shown.gadget, glowW, glowH);  // torso_gadgets.txt's marker
                // The weapons and scabbards on the ground, and their markers (weapon_finder.txt).
                for (const glow::Glow& dropped : shown.dropped) {
                    highlight::DrawBoxed(g_list, dropped, glowW, glowH);
                }
                highlight::DrawBoxed(g_list, shown.mount, glowW, glowH);    // his horse's reins: grab to get on
                for (const glow::Glow& marker : shown.markers) {
                    highlight::DrawBoxed(g_list, marker, glowW, glowH);
                }
                // Ki sense (ki_levels.txt, game/KiSense.h): the marks, and the Ki over the close ones.
                for (const glow::Glow& mark : shown.kiMarks) {
                    highlight::DrawBoxed(g_list, mark, glowW, glowH);
                }
                for (const glow::Glow& digit : shown.kiDigits) {
                    highlight::DrawBoxed(g_list, digit, glowW, glowH);
                }
                // The torso gadgets, worn or held, lit by this eye's game image around them and
                // from the game's own sun or moon (light=game). game_depth.txt
                // (docs/GADGET-RENDER-PLAN.md): hidden behind the game's own surfaces, with the
                // main depth copied at the same present as this image (each eye its own, under
                // native stereo's two renders too; at the game's render size under its upscaler),
                // and then without the stand-in shapes of his arms (occluders=auto). Not while
                // the old depth warp makes both eyes from the middle image.
                const capture::Frame& meshFrame = g_frames[stereo ? eye : 1];
                const gamedepth::FileSettings meshDepth = maindepth::GameDepth();
                ID3D12Resource* meshDepthTexture =
                    meshDepth.depth.on && meshFrame.depth && !g_reproject
                        ? capture::SlotDepth(meshFrame.slot)
                        : nullptr;
                gadgetmesh::GameDepthInput meshDepthInput;
                meshDepthInput.texture = meshDepthTexture;
                meshDepthInput.params = gamedepth::ParamsFor(meshDepth.depth);
                meshDepthInput.dropOccluders = !meshDepth.keepOccluders;
                meshDepthInput.softEdge = meshDepth.softEdge;
                meshDepthInput.fadeCm = meshDepth.fadeCm;
                // A made frame: its world is the newer image's moved by the camera's turn, and
                // the depth is the newer image's: read it where that image had each pixel.
                if (madeShift.ok) {
                    fgoverlay::ShiftPixels(madeShift, static_cast<float>(g_swapchainWidth),
                                           static_cast<float>(g_swapchainHeight), &meshDepthInput.movedX,
                                           &meshDepthInput.movedY);
                    if (meshDepthTexture) {
                        ++g_fgOverlaySeen.meshDepthMoved;
                    }
                }
                NoteGadgetDepth(meshDepth.depth.on, meshFrame.depth, meshDepthTexture != nullptr,
                                meshDepthTexture && !SlotDepthIsImageSize(meshFrame));
                // stereo_light=left: native stereo's right eye reads its gadgets' light from the
                // left eye's image of the same pair, where the left eye's gadgets read it
                // (Instance spot zw, projected with the left camera): both eyes lit the same.
                ID3D12Resource* meshLight = capture::SlotTexture(meshFrame.slot);
                bool lightFromLeft = false;
                if (stereo && eye == 1 && !g_reproject) {
                    const capture::Frame& leftFrame = g_frames[0];
                    ID3D12Resource* leftImage =
                        leftFrame.slot >= 0 ? capture::SlotTexture(leftFrame.slot) : nullptr;
                    lightFromLeft = meshDepth.stereoLightLeft && leftImage &&
                                    meshFrame.view.pair != 0 && meshFrame.view.eye == 1 &&
                                    leftFrame.view.pair == meshFrame.view.pair &&
                                    leftFrame.view.eye == 0;
                    if (lightFromLeft) {
                        meshLight = leftImage;
                    }
                    if (shown.meshes.count > 0) {
                        NoteGadgetStereoLight(lightFromLeft ? 1 : 0, meshDepth.stereoLightLeft);
                    }
                }
                gadgetmesh::Draw(g_list, shown.meshes, rtv, g_swapchainWidth, g_swapchainHeight,
                                 meshLight, meshDepthTexture ? &meshDepthInput : nullptr,
                                 lightFromLeft);
                // Gofu's paper talismans (render/Paper.h), behind the onryō's own hands and blade
                // where the game's depth says so, read as the gadget meshes' is.
                if (shown.paper.strength > 0.0f && paper::Ready()) {
                    const gamedepth::Params paperParams = gamedepth::ParamsFor(meshDepth.depth);
                    paper::DepthInput paperDepth;
                    paperDepth.texture = meshDepthTexture;
                    paperDepth.params[0] = paperParams.x;
                    paperDepth.params[1] = paperParams.y;
                    paperDepth.params[2] = paperParams.z;
                    paperDepth.params[3] = paperParams.w;
                    paperDepth.movedX = meshDepthInput.movedX;
                    paperDepth.movedY = meshDepthInput.movedY;
                    paper::Draw(g_list, shown.paper, g_swapchainWidth, g_swapchainHeight,
                                meshDepthTexture ? &paperDepth : nullptr);
                }
                // The light effects in the world (render/FxDepth.h, docs/JUTSU-FX.md): behind the game's
                // nearer surfaces, softly, and lighting them, with this eye's game depth as the gadget
                // meshes read it (a made frame's moved as theirs).
                fxdepth::Input fxDepthInput;
                const gamedepth::Params fxParams = gamedepth::ParamsFor(meshDepth.depth);
                fxDepthInput.texture = meshDepthTexture;
                fxDepthInput.params[0] = fxParams.x;
                fxDepthInput.params[1] = fxParams.y;
                fxDepthInput.params[2] = fxParams.z;
                fxDepthInput.params[3] = fxParams.w;
                fxDepthInput.movedX = meshDepthInput.movedX;
                fxDepthInput.movedY = meshDepthInput.movedY;
                const fxdepth::Input* fxDepth = meshDepthTexture ? &fxDepthInput : nullptr;
                sparks::Draw(g_list, shown.sparks, glowW, glowH, fxDepth);
                flame::Draw(g_list, shown.flame, glowW, glowH, fxDepth);  // Chi-Homura's own fire (chi_homura.txt `fx`)
                // The Spirit school's lights (game/jutsu: Hitodama's soul flames, and Gofu's talismans
                // with `look lights`), the same painter in their own colours.
                for (const flame::Shown& lights : shown.spirit) {
                    flame::Draw(g_list, lights, glowW, glowH, fxDepth);
                }
                // The onryō's arts (OnibiGame.h, TsukumoGame.h): Onibi's ghost fire, Tsukumo's spirit light.
                flame::Draw(g_list, shown.jutsuFire, glowW, glowH, fxDepth);
                flame::Draw(g_list, shown.jutsuSpirit, glowW, glowH, fxDepth);
                bolt::Draw(g_list, shown.bolt, glowW, glowH, fxDepth);  // Ikazuchi's lightning (render/BoltMath.h)
                // The game's prompts and markers where it drew them in this eye's world, out
                // of a fight (xr/WorldUi.h): the UI pass's own pixels over the clean world,
                // outside the HUD's quads (they keep the edges), so nothing is shown twice.
                const capture::Frame& eyeFrame = g_frames[stereo ? eye : 1];
                // vr-ui-layer: not while the VR UI window's band has the whole UI (no double image).
                if (uiShare > 0.0f && eyeFrame.clean && eyeFrame.beforeUi &&
                    !uiwindow::EyesLeaveUi(uiwindowlayer::CurrentMode(), uiwindowlayer::CurrentSettings())) {
                    D3D12_GPU_DESCRIPTOR_HANDLE after = g_srvHeap->GetGPUDescriptorHandleForHeapStart();
                    D3D12_GPU_DESCRIPTOR_HANDLE before = after;
                    after.ptr += static_cast<UINT64>(2 * capture::kSlots + eyeFrame.slot) * g_srvSize;
                    before.ptr += static_cast<UINT64>(capture::kSlots + eyeFrame.slot) * g_srvSize;
                    // Native stereo: the UI was drawn once, from the middle; it is moved to this
                    // eye as if 2 m away (NativeStereo.h kUiCm), not left at infinity.
                    D3D12_VIEWPORT uiViewport = viewport;  // RecordEyes draws its moved rectangles in it
                    if (reproject) {
                        D3D12_VIEWPORT moved = viewport;
                        moved.TopLeftX += nativestereo::FixedDepthShiftPx(
                            static_cast<int>(eye), xr::HalfIpdMetres(),
                            g_reprojectSettings.ipdScale, eyeFrame.view.tanH,
                            static_cast<float>(g_swapchainWidth));
                        g_list->RSSetViewports(1, &moved);
                        uiViewport = moved;
                    }
                    // Over a made frame: the UI pass's pixels moved by the camera's turn to the
                    // made frame (fix/fg-pingpong-all; they are the newer image's).
                    if (madeShift.ok && !reproject) {
                        D3D12_VIEWPORT moved = viewport;
                        float dx = 0.0f, dy = 0.0f;
                        fgoverlay::ShiftPixels(madeShift, static_cast<float>(g_swapchainWidth),
                                               static_cast<float>(g_swapchainHeight), &dx, &dy);
                        moved.TopLeftX += dx;
                        moved.TopLeftY += dy;
                        g_list->RSSetViewports(1, &moved);
                        uiViewport = moved;
                        ++g_fgOverlaySeen.prompts;
                    }
                    hudlayer::RecordEyes(g_list, g_srvHeap, after, before, uiShare,
                                         worldui::EyesMode(hudlayer::Wanted()), uiViewport);
                    if (reproject || madeShift.ok) {
                        g_list->RSSetViewports(1, &viewport);
                    }
                }
                // The comfort vignette, over the world and before the HUD's quads, round
                // about where this image is looked at from (comfort_vignette.txt).
                if (vignette::Ready()) {
                    vignette::Draw(g_list, ShownFrustum(views, perEye ? eye : 1u, perEye),
                                   vignetteShape);
                }
                DrawCalibrationPrompt(overlayView);
                DrawVrMenu(overlayView);  // the VR menu, over all of it (docs/VR-MENU.md)
            }
            DrawSkipRing(views, eye, perEye, shown.vr);
        } else {
            const float left[4] = {0.25f, 0.05f, 0.05f, 1.0f};
            const float right[4] = {0.05f, 0.05f, 0.25f, 1.0f};
            g_list->ClearRenderTargetView(rtv, eye == 0 ? left : right, 0, nullptr);
        }
    }

    RecordHud(haveGame);  // the HUD in VR
    // hud.txt snapshot (xr/HudSnapshot.h): the UI image and the HUD's image, read back when due.
    hudsnap::Record(g_list, g_exeDir, haveGame ? capture::SlotUiAfter(g_frames[1].slot) : nullptr,
                    hudlayer::DrawnImage());
    RecordUiWindow();     // vr-ui-layer: the VR UI window
    // xr_capture.txt (xr/XrCapture.h): the HUD's image as the runtime gets it, and on a recorded
    // frame the eye images as drawn (the right one always: mono and the screen show it).
    if (xrcapture::Active()) {
        XrSwapchain hudChain = XR_NULL_HANDLE;
        if (ID3D12Resource* hudImage = hudlayer::DrawnImage(&hudChain)) {
            xrcapture::Tap(g_list, hudChain, hudImage, g_swapchainFormat);
        }
        if (xrcapture::Due()) {
            xrcapture::Tap(g_list, g_eyeSwapchain[1], targets[1], g_swapchainFormat);
            if (xrcapture::WantsLeft()) xrcapture::Tap(g_list, g_eyeSwapchain[0], targets[0], g_swapchainFormat);
        }
    }
    LogHighlight();
    LogFgOverlays();      // fix/fg-pingpong-all

    const bool capture = g_readback[0] && ((g_frameCounter++ % 45) == 0);
    if (capture) {
        CapturePreview(targets);
    }
    frametime::End(frametime::Work::Eyes, timed, g_list);
    g_list->Close();
    clock.Lap(looptiming::Stage::Record);

    ID3D12CommandList* lists[] = {g_list};
    g_queue->ExecuteCommandLists(1, lists);
    ++g_fenceValue;
    g_queue->Signal(g_fence, g_fenceValue);
    g_fence->SetEventOnCompletion(g_fenceValue, g_fenceEvent);
    clock.Lap(looptiming::Stage::Submit);
    if (WaitForSingleObject(g_fenceEvent, 1000) != WAIT_OBJECT_0) {
        static uint32_t slow = 0;
        if (++slow <= 3) {
            Log("xr: the GPU did not finish the headset's frame within 1 s (%u)", slow);
        }
        crash::CheckDevice(g_device, S_OK, "the headset's frame");
    } else {
        xrcapture::QueueIdle();  // every list on the queue before this frame's is done
    }
    clock.Lap(looptiming::Stage::Gpu);

    if (capture) {
        void* left = nullptr;
        void* right = nullptr;
        if (SUCCEEDED(g_readback[0]->Map(0, nullptr, &left)) && left) {
            if (g_readback[1] && SUCCEEDED(g_readback[1]->Map(0, nullptr, &right)) && right) {
                WritePreviewBmp(static_cast<const uint8_t*>(left),
                                static_cast<const uint8_t*>(right), g_swapchainWidth,
                                g_swapchainHeight, g_readbackPitch);
                g_readback[1]->Unmap(0, nullptr);
            } else {
                WritePreviewBmp(static_cast<const uint8_t*>(left), nullptr,
                                g_swapchainWidth, g_swapchainHeight, g_readbackPitch);
            }
            g_readback[0]->Unmap(0, nullptr);
        }
        clock.Lap(looptiming::Stage::Preview);
    }

    for (int eye = 0; eye < 2; ++eye) {
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_eyeSwapchain[eye], &release);
        layerstall::Chains().Release(layerstall::Chain::Eyes);
    }
    hudlayer::Release();  // the HUD in VR
    uiwindowlayer::Release();  // vr-ui-layer
    clock.Lap(looptiming::Stage::Images);
    g_eyeKeeper.Drawn(picture, GetTickCount64());
    return true;
}

void UpdateOrientation(const XrQuaternionf& q) {
    // Yaw around Y, pitch around X, from a unit quaternion (w, x, y, z).
    const float w = q.w;
    const float x = q.x;
    const float y = q.y;
    const float z = q.z;
    const float yaw = std::atan2(2.0f * (w * y + x * z), 1.0f - 2.0f * (y * y + z * z));
    const float sinPitch = 2.0f * (w * x - y * z);
    const float pitch = std::asin(sinPitch < -1.0f ? -1.0f : (sinPitch > 1.0f ? 1.0f : sinPitch));
    static bool centered = false;
    static float centerYaw = 0.0f;
    static float centerPitch = 0.0f;
    if (!centered) {
        centerYaw = yaw;
        centerPitch = pitch;
        centered = true;
        Log("xr: recentered at yaw=%.2f pitch=%.2f deg", yaw * 57.2957795f,
            pitch * 57.2957795f);
    }
    float deltaYaw = yaw - centerYaw;
    while (deltaYaw > 3.14159265f) {
        deltaYaw -= 6.28318531f;
    }
    while (deltaYaw < -3.14159265f) {
        deltaYaw += 6.28318531f;
    }
    g_yaw.store(-deltaYaw * 57.2957795f, std::memory_order_relaxed);
    g_pitch.store((pitch - centerPitch) * 57.2957795f, std::memory_order_relaxed);
}

// The launcher's calibration before the game holds the headset (black) until the game has it
// (game/CalibrationPrompt.h HandOver): it is told when the session is about to be made, and when
// the first image is given to the headset. No launcher, no events: nothing happens.

void SignalLauncher(const wchar_t* name) {
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    if (event) {
        SetEvent(event);
        CloseHandle(event);
        Log("xr: told the launcher (%ls)", name);
    }
}

// headset-rate (xr/RefreshRate.h): the runtime's listed rates and its refresh rate now, logged
// at the session's start (the extension is asked for only when listed). XR thread.
void SetupRefreshRate() {
    g_xrEnumerateRefresh = nullptr;
    g_xrGetRefresh = nullptr;
    g_xrRequestRefresh = nullptr;
    g_refreshListedCount = 0;
    if (!g_fbRefreshExt) {
        Log("headset rate: the runtime has no XR_FB_display_refresh_rate: the mod cannot ask for a rate; the 10 s "
            "check still runs");
        return;
    }
    xrGetInstanceProcAddr(g_instance, "xrEnumerateDisplayRefreshRatesFB",
                          reinterpret_cast<PFN_xrVoidFunction*>(&g_xrEnumerateRefresh));
    xrGetInstanceProcAddr(g_instance, "xrGetDisplayRefreshRateFB",
                          reinterpret_cast<PFN_xrVoidFunction*>(&g_xrGetRefresh));
    xrGetInstanceProcAddr(g_instance, "xrRequestDisplayRefreshRateFB",
                          reinterpret_cast<PFN_xrVoidFunction*>(&g_xrRequestRefresh));
    char listed[160] = "none";
    if (g_xrEnumerateRefresh) {
        uint32_t n = 0;
        if (XR_SUCCEEDED(g_xrEnumerateRefresh(g_session, 0, &n, nullptr)) && n > 0) {
            if (n > 16) n = 16;
            uint32_t got = 0;
            if (XR_SUCCEEDED(g_xrEnumerateRefresh(g_session, n, &got, g_refreshListed))) {
                g_refreshListedCount = got;
                int used = 0;
                for (uint32_t i = 0; i < got && used >= 0 && used < static_cast<int>(sizeof(listed)); ++i) {
                    used += std::snprintf(listed + used, sizeof(listed) - static_cast<size_t>(used), "%s%.1f",
                                          i ? ", " : "", static_cast<double>(g_refreshListed[i]));
                }
            }
        }
    }
    float now = 0.0f;
    const bool haveNow = g_xrGetRefresh && XR_SUCCEEDED(g_xrGetRefresh(g_session, &now));
    Log("headset rate: the runtime lists %s Hz; its refresh rate now %.1f Hz%s (calls: enumerate %s, get %s, "
        "request %s)",
        listed, haveNow ? static_cast<double>(now) : 0.0, haveNow ? "" : " (not known)",
        g_xrEnumerateRefresh ? "yes" : "no", g_xrGetRefresh ? "yes" : "no", g_xrRequestRefresh ? "yes" : "no");
}

// The runtime's refresh rate now (0: not known). XR thread.
double FbRefreshNow() {
    float now = 0.0f;
    if (!g_xrGetRefresh || g_session == XR_NULL_HANDLE || XR_FAILED(g_xrGetRefresh(g_session, &now))) return 0.0;
    return static_cast<double>(now);
}

// Asks the runtime for `hz` and logs what it says. XR thread.
void RequestRefresh(double hz, const char* why) {
    if (!g_xrRequestRefresh || hz <= 0.0) return;
    const double before = FbRefreshNow();
    const XrResult r = g_xrRequestRefresh(g_session, static_cast<float>(hz));
    Log("headset rate: asked the runtime for %.1f Hz (%s; its refresh rate was %.1f Hz): result %d%s", hz, why,
        before, static_cast<int>(r),
        XR_SUCCEEDED(r) ? " (the change is told by the runtime's event: `the runtime says the headset's rate went`)"
                        : " (REFUSED)");
}

// Each loop after xrEndFrame: the one request a session (after the frame period names a rate),
// and the 10 s check of the loop's real rate against it (xr/RefreshRate.h Judge). XR thread.
void RefreshTick(uint64_t waitUs, uint64_t endUs) {
    static refreshrate::Window window;
    static uint64_t since = 0;
    static uint64_t settingsRead = 0;
    static refreshrate::Settings settings;
    static bool asked = false;
    static bool reasked = false;
    static XrSession askedFor = XR_NULL_HANDLE;
    const uint64_t now = GetTickCount64();
    if (askedFor != g_session) {  // a new session: ask again
        askedFor = g_session;
        asked = false;
        reasked = false;
        since = 0;
    }
    if (!settingsRead || now - settingsRead >= 10000) {
        settingsRead = now;
        bool there = false;
        const std::string text = ReadSwitchText(refreshrate::kSwitchFile, &there);
        const refreshrate::Settings was = settings;
        settings = refreshrate::Parse(there, text);
        static bool logged = false;
        if (!logged || was.ask != settings.ask || was.hz != settings.hz || was.there != settings.there) {
            logged = true;
            Log("headset rate: %s: asks for %s (never a rate below the runtime's own)",
                there ? "headset_rate.txt" : "no headset_rate.txt", refreshrate::AskText(settings.ask));
            if (settings.ask == refreshrate::Ask::Hz) Log("headset rate: the number asked: %.1f Hz", settings.hz);
        }
    }
    const double periodHz = g_refresh.Hz();
    if (!asked && periodHz > 0.0) {
        asked = true;
        const double current = FbRefreshNow();
        const double want =
            refreshrate::Pick(settings, g_refreshListed, g_refreshListedCount, current, periodHz);
        if (want > 0.0) {
            RequestRefresh(want, refreshrate::AskText(settings.ask));
        } else {
            Log("headset rate: nothing asked (%s; the frame period names %.1f Hz, the runtime's refresh rate %.1f Hz, "
                "%u rates listed)",
                refreshrate::AskText(settings.ask), periodHz, current, g_refreshListedCount);
        }
    }
    // fix/heroine-body (bouts 393/394): xrEndFrame's own waits of 90 ms or more (100/200 ms in
    // Virtual Desktop: its submission of the previous frame), told every 10 s while there are
    // any, with how many came while the runtime's frame period named less than its refresh rate
    // (its own spacewarp). The mod's GPU work for the frame is already waited for in the loop.
    {
        static uint64_t stallSince = 0;
        static uint32_t stalls = 0, stalls190 = 0, inSpacewarp = 0;
        static double worstMs = 0.0;
        if (endUs >= 90000) {
            ++stalls;
            if (endUs >= 190000) ++stalls190;
            worstMs = std::max(worstMs, static_cast<double>(endUs) / 1000.0);
            const double fb = FbRefreshNow();
            if (periodHz > 0.0 && fb > 0.0 && periodHz < fb * 0.75) ++inSpacewarp;
        }
        if (!stallSince) stallSince = now;
        if (now - stallSince >= 10000) {
            if (stalls) {
                Log("xr end stalls 10 s: %u xrEndFrame waits of 90 ms or more (%u of 190 ms or more, worst "
                    "%.0f ms), %u of them while the runtime's frame period named less than its refresh rate "
                    "(its own spacewarp); the mod's GPU work was done before each: the wait is the runtime's",
                    stalls, stalls190, worstMs, inSpacewarp);
            }
            stallSince = now;
            stalls = stalls190 = inSpacewarp = 0;
            worstMs = 0.0;
        }
    }
    if (!since) {
        since = now;
        window = refreshrate::Window{};
        return;
    }
    ++window.loops;
    window.waitMs += static_cast<double>(waitUs) / 1000.0;
    window.endMs += static_cast<double>(endUs) / 1000.0;
    if (now - since < 10000) return;
    window.seconds = static_cast<double>(now - since) / 1000.0;
    window.periodHz = periodHz;
    window.fbHz = FbRefreshNow();
    char line[640];
    refreshrate::Format(window, line, sizeof(line));
    Log("%s", line);
    // The runtime paces below its own period's rate while it says that rate: told once more what
    // its period names (one try a session; a listed rate only, never lower).
    if (!reasked && settings.ask != refreshrate::Ask::Keep &&
        refreshrate::Judge(window) == refreshrate::Verdict::EndPaced) {
        reasked = true;
        double want = 0.0;
        for (uint32_t i = 0; i < g_refreshListedCount; ++i) {
            if (std::fabs(static_cast<double>(g_refreshListed[i]) - periodHz) <= 1.0) want = g_refreshListed[i];
        }
        if (want > 0.0 && want >= window.fbHz - 0.5) {  // never lower
            RequestRefresh(want, "once more: the loop is held below the rate the frame period names");
        }
    }
    since = now;
    window = refreshrate::Window{};
}

// fix/vr-fg-refresh: every 10 s, 8 loops in a row while the eyes show the game, one line each:
// per eye real or made, the image's pair sequence, its made frame's ticket, the pose the layer
// gets (position, and the image's own), the image's camera time and the swapchain image. One
// headset run shows the order: made (pose halfway) before its real pair, both eyes in step.
void SubmitSample(bool showVr, const XrView drawViews[2], XrTime displayTime) {
    static uint64_t next = 0;
    static int left = 0;
    static uint64_t loop = 0;
    ++loop;
    const uint64_t now = GetTickCount64();
    if (!showVr) return;
    if (left == 0) {
        if (now < next) return;
        next = now + 10000;
        left = 8;
        Log("xr submit sample: the next 8 loops (eye: real|made, pair seq, made ticket, layer pose x/y/z cm, "
            "image pose x/y/z cm, camera qpc ms, swapchain image)");
    }
    --left;
    LARGE_INTEGER f{};
    QueryPerformanceFrequency(&f);
    const double perMs = static_cast<double>(f.QuadPart) / 1000.0;
    char eyes[2][256];
    for (int eye = 0; eye < 2; ++eye) {
        const capture::Frame& fr = g_frames[eye];
        const XrVector3f& lp = drawViews[eye].pose.position;
        const float* ip = fr.view.head.position;
        std::snprintf(eyes[eye], sizeof(eyes[eye]),
                      "%s %s seq %llu ticket %llu layer (%.1f %.1f %.1f) image (%.1f %.1f %.1f) cam %.1f idx %d",
                      eye ? "R" : "L", fsrfg::ShowingMade(eye) ? "MADE" : "real",
                      static_cast<unsigned long long>(fr.sequence), static_cast<unsigned long long>(fr.fgGame),
                      lp.x * 100.0f, lp.y * 100.0f, lp.z * 100.0f, ip[0] * 100.0f, ip[1] * 100.0f, ip[2] * 100.0f,
                      perMs > 0.0 ? static_cast<double>(fr.view.cameraQpc) / perMs : 0.0, g_eyeImageIndex[eye]);
    }
    Log("xr submit sample: loop %llu display %.1f ms: %s | %s", static_cast<unsigned long long>(loop),
        static_cast<double>(displayTime) / 1.0e6, eyes[0], eyes[1]);
}

bool TryCreateSession() {
    SignalLauncher(prompt::kXrStartingEvent);
    uint32_t extensionCount = 0;
    xrEnumerateInstanceExtensionProperties(nullptr, 0, &extensionCount, nullptr);
    XrExtensionProperties* extensions = new XrExtensionProperties[extensionCount];
    for (uint32_t i = 0; i < extensionCount; ++i) {
        extensions[i] = {XR_TYPE_EXTENSION_PROPERTIES};
    }
    uint32_t written = 0;
    xrEnumerateInstanceExtensionProperties(nullptr, extensionCount, &written, extensions);
    bool d3d12 = false;
    bool cylinder = false;
    bool refreshRate = false;
    bool profileExt[bindings::kProfileCount] = {};
    bool dpad = false;
    for (uint32_t i = 0; i < written; ++i) {
        if (std::strcmp(extensions[i].extensionName, XR_KHR_D3D12_ENABLE_EXTENSION_NAME) == 0) {
            d3d12 = true;
        }
        if (std::strcmp(extensions[i].extensionName,
                        XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME) == 0) {
            cylinder = true;
        }
        if (std::strcmp(extensions[i].extensionName,
                        XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME) == 0) {
            refreshRate = true;
        }
        for (int p = 0; p < bindings::kProfileCount; ++p) {
            if (bindings::kProfiles[p].extension &&
                std::strcmp(extensions[i].extensionName, bindings::kProfiles[p].extension) == 0) {
                profileExt[p] = true;
            }
        }
        if (std::strcmp(extensions[i].extensionName, bindings::kDpadExtension) == 0) dpad = true;
    }
    delete[] extensions;
    if (!d3d12) {
        Log("xr: runtime does not expose %s", XR_KHR_D3D12_ENABLE_EXTENSION_NAME);
        return false;
    }

    // The floating UI's curved screen is a cylinder layer (XR_KHR_composition_layer_cylinder):
    // asked for only when the runtime lists it, so a runtime without it still starts, with a
    // flat screen.
    // XR_FB_display_refresh_rate, when listed: its event tells the frame-rate cap (xr/FpsCap.h)
    // at once that the headset's rate changed; without it the cap follows xrWaitFrame's period.
    const char* enabled[4 + bindings::kProfileCount] = {XR_KHR_D3D12_ENABLE_EXTENSION_NAME};
    uint32_t enabledCount = 1;
    if (cylinder) enabled[enabledCount++] = XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME;
    if (refreshRate) enabled[enabledCount++] = XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME;
    g_fbRefreshExt = refreshRate;
    // controller-profiles (xr/ControllerBindings.h): each controller profile's extension and
    // XR_EXT_dpad_binding (trackpad zones), when listed; none with controller_profiles.txt "touch".
    {
        bool there = false;
        const std::string text = ReadSwitchText(bindings::kSwitchFile, &there);
        g_touchOnly = bindings::Parse(there, text).touchOnly;
        std::string named;
        for (int p = 0; p < bindings::kProfileCount; ++p) {
            g_profileExt[p] = profileExt[p] && !g_touchOnly;
            if (g_profileExt[p]) {
                enabled[enabledCount++] = bindings::kProfiles[p].extension;
                named += std::string(named.empty() ? "" : ", ") + bindings::kProfiles[p].extension;
            }
        }
        g_dpadExt = dpad && !g_touchOnly;
        if (g_dpadExt) {
            enabled[enabledCount++] = bindings::kDpadExtension;
            named += std::string(named.empty() ? "" : ", ") + bindings::kDpadExtension;
        }
        Log("xr: controller profiles: %s; extensions on: %s", there ? "controller_profiles.txt" : "no controller_profiles.txt",
            g_touchOnly ? "none (touch only)" : (named.empty() ? "none listed by the runtime" : named.c_str()));
    }
    Log("xr: %s", refreshRate ? "XR_FB_display_refresh_rate on: the fps cap hears of rate changes"
                              : "no XR_FB_display_refresh_rate: the fps cap follows the frame period");
    XrInstanceCreateInfo createInfo{XR_TYPE_INSTANCE_CREATE_INFO};
    createInfo.enabledExtensionCount = enabledCount;
    createInfo.enabledExtensionNames = enabled;
    std::snprintf(createInfo.applicationInfo.applicationName,
                  XR_MAX_APPLICATION_NAME_SIZE, "TsushimaVR");
    createInfo.applicationInfo.applicationVersion = 1;
    std::snprintf(createInfo.applicationInfo.engineName, XR_MAX_ENGINE_NAME_SIZE,
                  "TsushimaVR");
    createInfo.applicationInfo.engineVersion = 1;
    createInfo.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    if (!Check(xrCreateInstance(&createInfo, &g_instance), "xrCreateInstance")) {
        return false;
    }
    g_cylinderExtension = cylinder;
    Log("xr: cylinder layers %s (the floating UI's screen is %s)",
        cylinder ? "available" : "not offered by the runtime", cylinder ? "curved" : "flat");

    XrSystemGetInfo systemInfo{XR_TYPE_SYSTEM_GET_INFO};
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (!Check(xrGetSystem(g_instance, &systemInfo, &g_system), "xrGetSystem")) {
        return false;
    }
    {
        XrSystemProperties properties{XR_TYPE_SYSTEM_PROPERTIES};
        if (XR_SUCCEEDED(xrGetSystemProperties(g_instance, g_system, &properties)) &&
            properties.graphicsProperties.maxLayerCount > 0) {
            g_maxLayers = properties.graphicsProperties.maxLayerCount;
        }
        strncpy_s(g_xrSystemName, properties.systemName, _TRUNCATE);
        XrInstanceProperties instance{XR_TYPE_INSTANCE_PROPERTIES};
        if (XR_SUCCEEDED(xrGetInstanceProperties(g_instance, &instance))) {
            strncpy_s(g_xrRuntimeName, instance.runtimeName, _TRUNCATE);
        }
        Log("xr: the runtime takes up to %u layers a frame", g_maxLayers);
    }
    crash::Mark(progress::Stage::Headset);

    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    if (!WaitForDevice(&device, &queue)) {
        Log("xr: no game D3D12 device/queue observed; head tracking unavailable");
        return false;
    }

    PFN_xrGetD3D12GraphicsRequirementsKHR getRequirements = nullptr;
    if (!Check(xrGetInstanceProcAddr(g_instance, "xrGetD3D12GraphicsRequirementsKHR",
                                     reinterpret_cast<PFN_xrVoidFunction*>(&getRequirements)),
               "xrGetInstanceProcAddr(xrGetD3D12GraphicsRequirementsKHR)")) {
        return false;
    }
    XrGraphicsRequirementsD3D12KHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
    if (!Check(getRequirements(g_instance, g_system, &requirements),
               "xrGetD3D12GraphicsRequirementsKHR")) {
        return false;
    }
    Log("xr: adapter LUID %08X%08X, min feature level 0x%X",
        static_cast<unsigned>(requirements.adapterLuid.HighPart),
        requirements.adapterLuid.LowPart, static_cast<unsigned>(requirements.minFeatureLevel));

    // The headset's own queue (2026-12-09): on the game's present queue the headset's few draws
    // waited behind every game frame already queued, and the XR thread waits for them on the
    // CPU: in a GPU-bound fight its loop ran at 25 fps (38-41 ms a loop) while the game made 75.
    // xr_game_queue.txt goes back to it.
    queue = HeadsetQueue(device, queue);

    XrGraphicsBindingD3D12KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D12_KHR};
    binding.device = device;
    binding.queue = queue;

    XrSessionCreateInfo sessionInfo{XR_TYPE_SESSION_CREATE_INFO};
    sessionInfo.next = &binding;
    sessionInfo.systemId = g_system;
    if (!Check(xrCreateSession(g_instance, &sessionInfo, &g_session), "xrCreateSession")) {
        return false;
    }

    XrReferenceSpaceCreateInfo spaceInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    spaceInfo.poseInReferenceSpace = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
    if (!Check(xrCreateReferenceSpace(g_session, &spaceInfo, &g_space),
               "xrCreateReferenceSpace")) {
        return false;
    }

    SetupRefreshRate();
    g_device = device;
    g_queue = queue;
    CreateActions();
    if (!CreateSwapchain()) {
        Log("xr: swapchain unavailable; headset will show black");
    }
    return true;
}

// One attempt leaves partial handles behind on failure; tear them down so the
// next retry starts clean (no leaked instances when the headset is absent).
bool CreateSession() {
    if (TryCreateSession()) {
        return true;
    }
    if (g_session != XR_NULL_HANDLE) {
        xrDestroySession(g_session);
        g_session = XR_NULL_HANDLE;
    }
    g_space = XR_NULL_HANDLE;
    if (g_instance != XR_NULL_HANDLE) {
        xrDestroyInstance(g_instance);
        g_instance = XR_NULL_HANDLE;
    }
    g_system = XR_NULL_SYSTEM_ID;
    return false;
}

// Each XR loop: what the watch of a long menu press needs (xr/MenuHold.h): the desktop's
// foreground and the game's window activations kept from it (platform/FocusGuard.h), the game's
// own menu, the loop itself; its one line once the watch is over.
void MenuHoldTick() {
    const uint64_t now = GetTickCount64();
    static uint32_t lastChanges = 0;
    static uint32_t lastKept = 0;
    static bool lastMenu = false;
    static bool seeded = false;
    static bool watching = false;
    const focus::Foreground foreground = focus::CurrentForeground();
    const uint32_t kept = focus::DeactivationsKept();
    if (!seeded) {
        seeded = true;
        lastChanges = foreground.changes;
        lastKept = kept;
    }
    // The game's menus read only while a watch is open (88 screens a read).
    int screen = -1;
    const bool active = g_menuHold.Active();
    const bool menu = active ? mainmenu::GameMenuUp(nullptr, &screen) : false;
    if (active && !watching) lastMenu = menu;  // a menu already up at the let-go is not news
    watching = active;
    if (foreground.changes != lastChanges) {
        lastChanges = foreground.changes;
        g_menuHold.Foreground(now, foreground.game, foreground.exe);
    }
    if (kept != lastKept) {
        g_menuHold.Kept(now, kept - lastKept);
        lastKept = kept;
    }
    if (active && menu != lastMenu) {
        lastMenu = menu;
        g_menuHold.GameMenu(now, menu, screen >= 0 ? gamemenu::ScreenName(screen) : "");
    }
    g_menuHold.Loop(now);
    std::string line;
    if (g_menuHold.Due(now, g_refresh.Hz(), &line)) {
        Log("%s", line.c_str());
    }
}

void PumpEvents(bool& running, bool& beginSession) {
    XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(g_instance, &event) == XR_SUCCESS) {
        if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            const auto* changed = reinterpret_cast<XrEventDataSessionStateChanged*>(&event);
            {
                // One line a change: a runtime's own menu over the game (the session VISIBLE, not
                // FOCUSED) takes the controllers away from the mod (bout 356's long menu presses).
                static const char* const kStates[] = {"unknown", "idle", "ready", "synchronized",
                                                      "visible", "focused", "stopping",
                                                      "loss pending", "exiting"};
                const int state = static_cast<int>(changed->state);
                Log("xr: the session is now %s%s", state >= 0 && state <= 8 ? kStates[state] : "?",
                    changed->state == XR_SESSION_STATE_VISIBLE
                        ? " (the runtime's own menu or overlay has the controllers; the head keeps "
                          "the view)"
                        : "");
                g_menuHold.Session(GetTickCount64(), changed->state == XR_SESSION_STATE_FOCUSED,
                                   state >= 0 && state <= 8 ? kStates[state] : "?");
            }
            g_sessionVisible.store(changed->state == XR_SESSION_STATE_VISIBLE ||
                                       changed->state == XR_SESSION_STATE_FOCUSED,
                                   std::memory_order_relaxed);
            switch (changed->state) {
                case XR_SESSION_STATE_READY:
                    beginSession = true;
                    g_sessionFocused.store(false, std::memory_order_relaxed);
                    break;
                case XR_SESSION_STATE_FOCUSED:
                    g_sessionFocused.store(true, std::memory_order_relaxed);
                    g_sessionEpoch.fetch_add(1, std::memory_order_relaxed);
                    break;
                case XR_SESSION_STATE_VISIBLE:
                case XR_SESSION_STATE_SYNCHRONIZED:
                case XR_SESSION_STATE_STOPPING:
                    g_sessionFocused.store(false, std::memory_order_relaxed);
                    if (changed->state == XR_SESSION_STATE_STOPPING) {
                        xrEndSession(g_session);
                        running = false;
                    }
                    break;
                case XR_SESSION_STATE_EXITING:
                case XR_SESSION_STATE_LOSS_PENDING:
                    running = false;
                    break;
                default:
                    break;
            }
        }
        if (event.type == XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) {
            g_thumbSourcesAsk.store(true, std::memory_order_relaxed);  // thumb sense: the controllers changed
            g_bindingAuditAsk.store(true, std::memory_order_relaxed);  // the intents' binding audit
        }
        if (event.type == XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB) {
            const auto* changed =
                reinterpret_cast<XrEventDataDisplayRefreshRateChangedFB*>(&event);
            g_fbRefreshHz.store(changed->toDisplayRefreshRate, std::memory_order_relaxed);
            Log("xr: the runtime says the headset's rate went %.1f -> %.1f Hz",
                static_cast<double>(changed->fromDisplayRefreshRate),
                static_cast<double>(changed->toDisplayRefreshRate));
        }
        event = {XR_TYPE_EVENT_DATA_BUFFER};
    }
}

// The end of one XR loop: its time and what the frame source said, and once a second, while
// in play with fewer than 60 new images shown, where the time went (xr/LoopTiming.h).
void StarveTick(uint64_t loopStart, pairpick::Why why, bool inPlay) {
    looptiming::Got got = looptiming::Got::Nothing;
    switch (why) {
        case pairpick::Why::New: got = looptiming::Got::New; break;
        case pairpick::Why::NoNewImage: got = looptiming::Got::NoNewImage; break;
        case pairpick::Why::WaitPartner: got = looptiming::Got::WaitPartner; break;
        case pairpick::Why::CopyLate: got = looptiming::Got::CopyLate; break;
        case pairpick::Why::Nothing: got = looptiming::Got::Nothing; break;
    }
    g_meter.EndLoop(static_cast<uint32_t>(NowUs() - loopStart), got, inPlay);
    looptiming::Second second;
    if (!g_meter.Roll(GetTickCount64(), &second)) {
        return;
    }
    static capture::Stats previous{};
    static bool havePrevious = false;
    const capture::Stats stats = capture::GetStats();
    second.captured = stats.submitted - previous.submitted;
    second.imagesShown = stats.shownImages - previous.shownImages;
    const bool first = !havePrevious;
    previous = stats;
    havePrevious = true;
    if (first || !looptiming::WorthLogging(second)) {
        return;
    }
    char times[1024];
    char counts[512];
    looptiming::Format(second, times, sizeof(times), counts, sizeof(counts));
    Log("%s", times);
    Log("%s", counts);
}

// The frame-rate cap's stall backoff (xr/FpsCap.h), once a second on the XR thread: stalls two
// seconds in a row lower the game's cap below the rate it reached, to give the GPU room for the
// streamer's encoder; stalls on while lowered: the game's GPU load is not the cause.
void FpsBackoffTick(uint32_t stalled) {
    if (!g_backoffOn.load(std::memory_order_relaxed)) {
        g_backoffCap.store(0.0f, std::memory_order_relaxed);
        return;
    }
    const double hz = fpscap::RefreshHz(g_displayPeriodNs.load(std::memory_order_relaxed));
    const double floorRate = hz > 0.0 ? hz : 72.0;
    const double rate = g_presentRate.load(std::memory_order_relaxed);
    const fpscap::BackoffSettings settings;
    const fpscap::Act act = g_fpsBackoff.Tick(settings, stalled, rate, floorRate);
    g_backoffCap.store(static_cast<float>(g_fpsBackoff.Cap()), std::memory_order_relaxed);
    switch (act) {
        case fpscap::Act::Lower:
            Log("fps cap: backoff: xrEndFrame stalled %u times in a second at %.0f presents/s: the "
                "cap lowered to %.0f for %u s (lowered %u; fps_cap.txt backoff off keeps it)",
                stalled, rate, g_fpsBackoff.Cap(), g_fpsBackoff.HoldS(), g_fpsBackoff.Lowers());
            break;
        case fpscap::Act::Restore:
            Log("fps cap: backoff: no stalls with the lower cap: the cap back (lowered again for "
                "longer if the stalls come back with it)");
            break;
        case fpscap::Act::Quit:
            Log("fps cap: backoff: xrEndFrame stalled %u times in a second with the lower cap: the "
                "game's GPU load is NOT the cause; the cap back, the backoff off for the session",
                stalled);
            break;
        case fpscap::Act::None:
            break;
    }
}

// Each loop's xrEndFrame under its layers (xr/LayerStall.h); once a second, with any stall, a
// line of which set of layers stalled and the swapchains' acquire/release balance, and the
// stall guard's turn.
void EndTick(const layerstall::Set& set, uint32_t endUs, bool inPlay) {
    g_endMeter.Add(set, endUs, inPlay);
    layerstall::Second second;
    if (!g_endMeter.Roll(GetTickCount64(), &second)) {
        return;
    }
    char chains[256];
    layerstall::Chains().FormatAndReset(chains, sizeof(chains));
    if (layerstall::WorthLogging(second)) {
        char line[1024];
        layerstall::Format(second, line, sizeof(line));
        Log("%s; %s", line, chains);
    }
    FpsBackoffTick(second.stalled);
    const bool guardOn = hudlayer::CurrentSettings().stallGuard;
    if (!guardOn) {
        return;
    }
    const layerstall::GuardSettings guard;
    switch (g_stallGuard.Tick(guard, second.inPlay * 2 > second.loops, second.stalledInPlay,
                              second.mostLayers)) {
        case layerstall::Act::Cut:
            Log("xr: stall guard: xrEndFrame stalled %u times in a second with %u layers in play: "
                "the HUD's parts on one band quad for %u s (cut %u; hud.txt stall_guard = 0 keeps "
                "the parts)",
                second.stalledInPlay, second.mostLayers, g_stallGuard.HoldS(), g_stallGuard.Cuts());
            break;
        case layerstall::Act::Restore:
            Log("xr: stall guard: no stalls with fewer layers: the HUD's parts back (they are cut "
                "again for longer if the stalls come back with them)");
            break;
        case layerstall::Act::Quit:
            Log("xr: stall guard: xrEndFrame stalled %u times in a second with only %u layers: the "
                "layers are NOT the cause; the HUD's parts back, the guard off for the session",
                second.stalledInPlay, second.mostLayers);
            break;
        case layerstall::Act::None:
            break;
    }
}

void ThreadMain() {
    frametime::NameThread(L"TsushimaVR headset");
    // The headset may connect after the game starts (Virtual Desktop). Retry
    // instead of giving up, so plugging in mid-session brings VR up without a
    // game restart.
    uint32_t attempt = 0;
    while (g_running.load(std::memory_order_relaxed)) {
        if (CreateSession()) {
            break;
        }
        ++attempt;
        if (attempt == 1 || attempt % 12 == 0) {
            Log("xr: session unavailable; retrying every 5 s (attempt %u)", attempt);
        }
        for (int i = 0; i < 50 && g_running.load(std::memory_order_relaxed); ++i) {
            Sleep(100);
        }
    }
    if (!g_running.load(std::memory_order_relaxed)) {
        return;
    }

    bool running = true;
    bool beginSession = false;
    bool sessionActive = false;
    while (g_running.load(std::memory_order_relaxed) && running) {
        if (exitguard::Exiting()) {  // the game is closing: park (ExitGuard.h)
            Sleep(50);
            continue;
        }
        const uint64_t loopStart = NowUs();
        StageClock clock;
        PumpEvents(running, beginSession);
        clock.Lap(looptiming::Stage::Events);
        if (beginSession && !sessionActive) {
            beginSession = false;
            XrSessionBeginInfo beginInfo{XR_TYPE_SESSION_BEGIN_INFO};
            beginInfo.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            if (Check(xrBeginSession(g_session, &beginInfo), "xrBeginSession")) {
                sessionActive = true;
                g_active.store(true, std::memory_order_relaxed);
                Log("xr: session running, sampling HMD orientation");
                crash::Mark(progress::Stage::Session);
                crash::Reassert();
            }
        }

        if (!sessionActive) {
            Sleep(10);
            continue;
        }

        XrFrameWaitInfo waitInfo{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState frameState{XR_TYPE_FRAME_STATE};
        const uint64_t waitStartUs = NowUs();
        const XrResult waitResult = xrWaitFrame(g_session, &waitInfo, &frameState);
        const uint64_t waitUs = NowUs() - waitStartUs;
        if (XR_FAILED(waitResult)) {
            Sleep(10);
            continue;
        }
        clock.Lap(looptiming::Stage::Wait);
        {
            // The headset's rate, followed live (xr/FpsCap.h RefreshTracker): the runtime's event
            // at once, else a stable change of the frame period.
            const double before = g_refresh.Hz();
            const float told = g_fbRefreshHz.exchange(0.0f, std::memory_order_relaxed);
            const bool byEvent = told > 0.0f && g_refresh.Force(told);
            if (byEvent ||
                g_refresh.Update(static_cast<uint64_t>(frameState.predictedDisplayPeriod))) {
                g_displayPeriodNs.store(g_refresh.PeriodNs(), std::memory_order_relaxed);
                Log("xr: headset rate %.1f -> %.1f Hz (%s)", before, g_refresh.Hz(),
                    byEvent ? "the runtime's event" : "xrWaitFrame's display period");
            }
        }
        XrFrameBeginInfo beginInfo{XR_TYPE_FRAME_BEGIN_INFO};
        if (XR_FAILED(xrBeginFrame(g_session, &beginInfo))) {
            Sleep(10);
            continue;
        }
        clock.Lap(looptiming::Stage::Begin);
        PollActions(frameState.predictedDisplayTime);
        clock.Lap(looptiming::Stage::Actions);

        XrViewLocateInfo locateInfo{XR_TYPE_VIEW_LOCATE_INFO};
        locateInfo.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        locateInfo.displayTime = frameState.predictedDisplayTime;
        locateInfo.space = g_space;
        XrViewState viewState{XR_TYPE_VIEW_STATE};
        XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
        uint32_t viewCount = 0;
        const XrResult locate = xrLocateViews(g_session, &locateInfo, &viewState, 2,
                                              &viewCount, views);
        if (XR_SUCCEEDED(locate) && viewCount > 0 &&
            (viewState.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT)) {
            // The single flat HUD quad is sized from the headset first (xr/HudSingle.h): taken once.
            if (viewCount >= 2) {
                const float fov0[4] = {views[0].fov.angleLeft, views[0].fov.angleRight, views[0].fov.angleUp,
                                       views[0].fov.angleDown};
                const float fov1[4] = {views[1].fov.angleLeft, views[1].fov.angleRight, views[1].fov.angleUp,
                                       views[1].fov.angleDown};
                hudlayer::SetHeadset(g_recommendedWidth, g_recommendedHeight, g_swapchainWidth, g_swapchainHeight,
                                     fov0, fov1);
            }
            hudlayer::Poll();  // the HUD's words apply (and log) while it is not drawn too
            static bool dumpedViews = false;
            if (!dumpedViews) {
                dumpedViews = true;
                Log("xr: views=%u flags=0x%llX", viewCount,
                    static_cast<unsigned long long>(viewState.viewStateFlags));
                for (uint32_t v = 0; v < viewCount && v < 2; ++v) {
                    const XrView& view = views[v];
                    Log("xr: view%u p=(%.3f,%.3f,%.3f) q=(%.3f,%.3f,%.3f,%.3f) "
                        "fov=(%.3f,%.3f,%.3f,%.3f)",
                        v, view.pose.position.x, view.pose.position.y, view.pose.position.z,
                        view.pose.orientation.x, view.pose.orientation.y,
                        view.pose.orientation.z, view.pose.orientation.w,
                        view.fov.angleLeft, view.fov.angleRight, view.fov.angleDown,
                        view.fov.angleUp);
                }
                if (viewCount >= 2) {
                    float tans[2][4];
                    for (int e = 0; e < 2; ++e) {
                        const XrFovf& f = views[e].fov;
                        tans[e][0] = std::tan(f.angleLeft);
                        tans[e][1] = std::tan(f.angleRight);
                        tans[e][2] = std::tan(f.angleUp);
                        tans[e][3] = std::tan(f.angleDown);
                    }
                    headsetres::SetEyeFov(tans[0], tans[1]);
                }
            }
            XrQuaternionf q = views[0].pose.orientation;
            const float length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
            if (length > 1.0e-5f) {
                q.w /= length;
                q.x /= length;
                q.y /= length;
                q.z /= length;
                UpdateOrientation(q);
            }
            // The head is the point between the eyes, not the left eye.
            const XrView& otherEye = views[viewCount > 1 ? 1 : 0];
            cameramath::HeadSample head;
            head.position[0] = (views[0].pose.position.x + otherEye.pose.position.x) * 0.5f;
            head.position[1] = (views[0].pose.position.y + otherEye.pose.position.y) * 0.5f;
            head.position[2] = (views[0].pose.position.z + otherEye.pose.position.z) * 0.5f;
            head.orientation[0] = q.x;
            head.orientation[1] = q.y;
            head.orientation[2] = q.z;
            head.orientation[3] = q.w;
            if (length > 1.0e-5f &&
                (viewState.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT)) {
                g_headSeq.fetch_add(1, std::memory_order_acq_rel);
                g_headSample = head;
                g_headSeq.fetch_add(1, std::memory_order_acq_rel);
            }
            LocateFloor(frameState.predictedDisplayTime);
            float needH = 0.0f;
            float needV = 0.0f;
            for (const XrView* view : {static_cast<const XrView*>(&views[0]), &otherEye}) {
                needH = std::max({needH, std::fabs(std::tan(view->fov.angleLeft)),
                                  std::fabs(std::tan(view->fov.angleRight))});
                needV = std::max({needV, std::fabs(std::tan(view->fov.angleUp)),
                                  std::fabs(std::tan(view->fov.angleDown))});
            }
            const float ipd[3] = {otherEye.pose.position.x - views[0].pose.position.x,
                                  otherEye.pose.position.y - views[0].pose.position.y,
                                  otherEye.pose.position.z - views[0].pose.position.z};
            const float halfIpd =
                0.5f * std::sqrt(ipd[0] * ipd[0] + ipd[1] * ipd[1] + ipd[2] * ipd[2]);
            g_halfIpd.store(halfIpd > 0.02f && halfIpd < 0.05f ? halfIpd : 0.0f,
                            std::memory_order_relaxed);
            for (int e = 0; e < 2; ++e) {
                const XrFovf& f = (e == 0 ? views[0] : otherEye).fov;
                g_eyeTan[e][0].store(std::tan(f.angleLeft), std::memory_order_relaxed);
                g_eyeTan[e][1].store(std::tan(f.angleRight), std::memory_order_relaxed);
                g_eyeTan[e][2].store(std::tan(f.angleUp), std::memory_order_relaxed);
                g_eyeTan[e][3].store(std::tan(f.angleDown), std::memory_order_relaxed);
            }
            g_needTanH.store(needH, std::memory_order_relaxed);
            g_needTanV.store(needV, std::memory_order_relaxed);
            for (int i = 0; i < 3; ++i) {
                g_headPosition[i].store(head.position[i], std::memory_order_relaxed);
                if (!g_headCentered) {
                    g_headCenter[i] = head.position[i];
                }
            }
            g_headCentered = true;
            g_headOrientation[0].store(views[0].pose.orientation.x, std::memory_order_relaxed);
            g_headOrientation[1].store(views[0].pose.orientation.y, std::memory_order_relaxed);
            g_headOrientation[2].store(views[0].pose.orientation.z, std::memory_order_relaxed);
            g_headOrientation[3].store(views[0].pose.orientation.w, std::memory_order_relaxed);
            g_headPoseValid.store(true, std::memory_order_relaxed);
            g_headPoseTick.store(GetTickCount64(), std::memory_order_relaxed);
        }

        // Whether the camera hook may use the head at all. Menu, cutscene and
        // gameplay are told apart by the camera's owner (CameraProbe), per image.
        // A runtime's own menu over the game (the session VISIBLE, not FOCUSED) takes only the
        // controllers: our frames are still the headset's picture, so the head keeps the view and
        // the pairs keep coming (OpenXR: VISIBLE, the frames shown, no input). Until 2026-12-16
        // the view fell back to the game's own camera on the floating screen there, and back again.
        const bool focused = g_sessionFocused.load(std::memory_order_relaxed);
        const bool wantImmersive = focused || g_sessionVisible.load(std::memory_order_relaxed);
        if (g_immersive.exchange(wantImmersive, std::memory_order_relaxed) != wantImmersive) {
            Log("xr: immersive rendering %s%s", wantImmersive ? "ON" : "OFF",
                wantImmersive && !focused
                    ? " (the session visible: a runtime's own menu over the game; the head keeps "
                      "the view, the controllers are the runtime's)"
                    : "");
        }

        clock.Lap(looptiming::Stage::Locate);
        // The previous frame's GPU work was waited for at the end of its render.
        capture::AcquireInfo acquired;
        capture::Acquire(g_device, g_srvHeap, g_srvSize, g_frames, &acquired);
        g_meter.AddLockWait(acquired.lockWaitUs);
        clock.Lap(looptiming::Stage::Acquire);
        XrView drawViews[2] = {views[0], views[1]};
        const bool diagnosticView = ProjectionTest() || ProjectionSliceOne();
        // flat_ui.txt (xr/FlatUi.h): the game waits for the player (a card, a time stop, a confirm
        // box): its flat image, UI and all, on the floating screen until it is dismissed.
        g_flatUiShown = UpdateFlatUi();
        // A game menu screen up (menu_button.txt screen, bout 251): its image on the floating
        // screen, never Jin's eyes with the menu unseen.
        const bool showVr = g_frames[1].slot >= 0 && g_frames[1].view.vr &&
                            g_frames[1].view.tanH > 0.0f && g_frames[1].view.tanV > 0.0f &&
                            !ingamemenu::GameMenuScreen() && !g_flatUiShown;
        // The floating screen with an image rendered from the head (the flat UI, or a game menu
        // screen in play): RenderTestPattern puts the image after the UI pass on it, as the flat
        // window shows it, not the eyes' world without the UI (a card was missing, bout 266).
        g_screenFromHead = !showVr && !diagnosticView && g_frames[1].slot >= 0 && g_frames[1].view.vr;
        if (showVr && !diagnosticView && g_maker.nextOverlay > 0) {
            // In play, and the prompt's panel was tried (made, or left out): the calibration
            // prompt may show (AutoCalibration.cpp).
            g_inPlayTick.store(GetTickCount64(), std::memory_order_relaxed);
        }
        // Native stereo (native_stereo.txt): one middle image with its depth, made into both eyes.
        maindepth::Poll();
        g_reprojectSettings = maindepth::Current();
        g_reproject = showVr && !diagnosticView && g_reprojectSettings.there && !ShowingPair() &&
                      !PanelMode() && g_frames[1].depth && SlotDepthIsImageSize(g_frames[1]) &&
                      stereoreproject::Ready() &&
                      xr::HalfIpdMetres() > 0.0f &&
                      stereoreproject::Bind(capture::SlotTexture(g_frames[1].slot),
                                            capture::SlotDepth(g_frames[1].slot));
        static bool loggedReproject = false;
        if (g_reproject != loggedReproject) {
            loggedReproject = g_reproject;
            Log("native stereo: the headset %s", g_reproject
                                                      ? "makes both eyes from the middle image and its depth"
                                                      : "shows the images as before");
        }
        // fsr_framegen.txt (render/FsrFrameGenGame.h, EXPERIMENTAL): each eye's made frame between the
        // real pairs (matched pairs from the head only), and whether this frame shows it.
        // fix/fsr-framegen-2: what the headset shows, for one decision with its reason
        // (render/FsrFrameGen.h Decide; ShowingPair's conditions, each named).
        {
            fsrfg::GateIn gate;
            gate.showVr = showVr && g_frames[0].slot >= 0;
            gate.diagnostic = diagnosticView;
            gate.leftVr = g_frames[0].view.vr;
            gate.rightVr = g_frames[1].view.vr;
            gate.leftPair = g_frames[0].view.pair;
            gate.rightPair = g_frames[1].view.pair;
            gate.reproject = g_reproject;
            gate.panel = PanelMode();
            fsrfg::Frame(g_device, g_exeDir, gate, g_frames,
                         static_cast<uint64_t>(frameState.predictedDisplayPeriod));
        }
        if (showVr && !diagnosticView) {
            // Show each image, and draw the body, with the pose and frustum the image
            // was rendered with. The runtime reprojects to the live head.
            for (int eye = 0; eye < 2; ++eye) {
                const capture::RenderedView& image = g_frames[eye].view;
                XrView& view = drawViews[eye];
                // Native stereo: the eye half the eye distance to its side of the middle view,
                // where the warp put it.
                const cameramath::HeadSample head =
                    g_reproject ? cameramath::EyeSample(image.head, eye,
                                                        xr::HalfIpdMetres() *
                                                            g_reprojectSettings.ipdScale)
                                : fsrfg::ShownHead(eye, image.head);  // the made frame's: halfway
                view.pose.position = {head.position[0], head.position[1], head.position[2]};
                view.pose.orientation = {head.orientation[0], head.orientation[1],
                                         head.orientation[2], head.orientation[3]};
                // Native stereo's eye_frustum=1 (docs/NATIVE-STEREO.md B12-B): a pair's image
                // drawn with its eye's own off-axis frustum is shown with it.
                float own[4];
                if (!g_reproject && image.pair != 0 && syncstereo::PairsPerTick() &&
                    syncstereo::geometry::ShownEyeFrustum(image.eye, image.tanH, image.tanV, own)) {
                    view.fov.angleLeft = std::atan(own[0]);
                    view.fov.angleRight = std::atan(own[1]);
                    view.fov.angleUp = std::atan(own[2]);
                    view.fov.angleDown = std::atan(own[3]);
                    continue;
                }
                view.fov.angleRight = std::atan(image.tanH);
                view.fov.angleLeft = -view.fov.angleRight;
                view.fov.angleUp = std::atan(image.tanV);
                view.fov.angleDown = -view.fov.angleUp;
            }
        }
        if (showVr && !diagnosticView) {
            g_shownVr.fetch_add(1, std::memory_order_relaxed);
            if (ShowingPair()) g_shownPairs.fetch_add(1, std::memory_order_relaxed);
        }
        static bool loggedPair = false;
        if (ShowingPair() != loggedPair) {
            loggedPair = !loggedPair;
            Log("xr: showing %s", loggedPair ? "matched stereo pairs" : "one image");
        }

        // The XR thread's feature rows (src/feature/Features.cpp, docs/FEATURE-BASE.md P6), at
        // two points of the frame. Here: the seamless boot (seamless_boot.txt), its stages before
        // the image is drawn (the vignette's fade is this frame's), and the black quad while it
        // holds; then the mod's fade (fade::ToBlack, xr/Fade.h), asked when the boot does not
        // cover: once fully black, the same quad, so the view is black even without the
        // vignette's pipeline.
        feature::XrFrameOut boot;
        feature::XrCtx xrFrame;
        xrFrame.out = &boot;
        xrFrame.projection = showVr && !diagnosticView;
        xrFrame.bDown = g_actionsReady && BoolState(g_bAction, g_handPaths[1]);
        xrFrame.canFade = vignette::Ready();
        feature::Table().Xr(xrFrame, feature::XrPoint::AfterViews);
        const bool fadeCover = !boot.cover && boot.fadeBlack;
        const bool cover = (boot.cover || fadeCover) && MakeBlackCover();
        DecideUiWindow(showVr || diagnosticView, cover || boot.cover);  // vr-ui-layer

        clock.Lap(looptiming::Stage::Acquire);  // with the native stereo bind and the boot
        bool rendered = false;
        if (XR_SUCCEEDED(locate) && viewCount == 2) {
            rendered = RenderTestPattern(drawViews, viewCount);  // times its own stages
        }
        SubmitSample(rendered && showVr && !diagnosticView, drawViews, frameState.predictedDisplayTime);
        clock.at = NowUs();

        XrCompositionLayerProjectionView projectionViews[2] = {
            {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
            {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        XrCompositionLayerProjection projection{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        if (rendered) {
            const bool stereo = ShowingPair() || g_reproject;  // each eye its own view
            const bool panelView = PanelMode();
            const bool projTest = ProjectionTest();
            const bool sliceOne = ProjectionSliceOne();
            for (uint32_t eye = 0; eye < viewCount && eye < 2; ++eye) {
                // Test mode uses real per-eye poses/slices so a full-field red/blue
                // result proves projection transport, not a mono quirk.
                const uint32_t sourceEye =
                    sliceOne ? 1u : ((stereo || projTest) ? eye : 1u);
                if (!stereo && !panelView && !projTest && !sliceOne) {
                    // Mono: present the right-eye image with the right-eye pose
                    // and FOV in BOTH views. Never use an identity pose here —
                    // VDXR renders an identity-pose projection as a screen.
                    projectionViews[eye].pose = drawViews[1].pose;
                } else {
                    projectionViews[eye].pose = drawViews[sourceEye].pose;
                }
                // Mono: same right-eye pose for both views and one symmetric
                // union FOV. Per-eye FOVs with a shared image create a horizontal
                // disparity that grows toward the edge (doubled vision).
                const bool mono = !stereo && !panelView && !projTest && !sliceOne;
                if (mono) {
                    XrFovf unionFov = drawViews[1].fov;
                    unionFov.angleLeft = std::min(drawViews[0].fov.angleLeft, drawViews[1].fov.angleLeft);
                    unionFov.angleRight = std::max(drawViews[0].fov.angleRight, drawViews[1].fov.angleRight);
                    unionFov.angleDown = std::min(drawViews[0].fov.angleDown, drawViews[1].fov.angleDown);
                    unionFov.angleUp = std::max(drawViews[0].fov.angleUp, drawViews[1].fov.angleUp);
                    projectionViews[eye].fov = unionFov;
                } else {
                    projectionViews[eye].fov = drawViews[sourceEye].fov;
                }
                projectionViews[eye].subImage.swapchain = g_eyeSwapchain[sourceEye];
                projectionViews[eye].subImage.imageRect.offset = {0, 0};
                projectionViews[eye].subImage.imageRect.extent = {
                    static_cast<int32_t>(g_swapchainWidth),
                    static_cast<int32_t>(g_swapchainHeight)};
                projectionViews[eye].subImage.imageArrayIndex = 0;
            }
            projection.space = g_space;
            projection.viewCount = viewCount > 2 ? 2 : viewCount;
            projection.views = projectionViews;
        }

        const bool firstPerson = showVr || diagnosticView;
        UpdateFloatingUi();
        // Not shown from the head: the game image on the screen (the floating UI's, or the
        // old one with no_floating_ui.txt).
        XrCompositionLayerQuad screenQuad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        XrCompositionLayerCylinderKHR screenCylinder{XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR};
        const XrCompositionLayerBaseHeader* screenLayer =
            ScreenLayer(views, viewCount, rendered && !firstPerson, &screenQuad, &screenCylinder);
        // The HUD in VR: its quads over the projection, in gameplay only. The parts need a
        // layer each, besides the projection.
        XrCompositionLayerQuad hudQuads[hud::kMostQuads];
        // The debug panel (debug_panel.txt): one quad over everything, its place kept from the
        // HUD's room. Not over the seamless boot's black.
        XrCompositionLayerQuad panelQuad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        bool panel = false;
        // A new item's banner (item_banner.txt, game/ItemBanner.h): a strip of the panel's layer,
        // on a quad of its own at the lower left, whether the panel is on or not.
        XrCompositionLayerQuad bannerQuad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        bool banner = false;
        if (rendered && !cover && g_maxLayers > 2 && viewCount >= 2) {
            const float head[3] = {(views[0].pose.position.x + views[1].pose.position.x) * 0.5f,
                                   (views[0].pose.position.y + views[1].pose.position.y) * 0.5f,
                                   (views[0].pose.position.z + views[1].pose.position.z) * 0.5f};
            const float orientation[4] = {views[0].pose.orientation.x, views[0].pose.orientation.y,
                                          views[0].pose.orientation.z, views[0].pose.orientation.w};
            panel = debugpanellayer::Layer(g_space, head, orientation, &panelQuad);
            banner = g_maxLayers > 2u + (panel ? 1u : 0u) &&
                     debugpanellayer::BannerLayer(g_space, head, orientation, &bannerQuad);
        }
        const uint32_t panelRoom = (panel ? 1u : 0u) + (banner ? 1u : 0u);
        // The in-game VR menu's panel and lasers (menu button, xr/MainMenuXr.h InGameLayers), over
        // everything; the HUD gives way to them.
        const XrCompositionLayerBaseHeader* inGameLayers[3] = {};
        const uint32_t inGameCount =
            rendered && !cover && g_maxLayers > 1 + panelRoom
                ? mainmenuxr::InGameLayers(g_space, inGameLayers, std::min<uint32_t>(g_maxLayers - 1 - panelRoom, 3u))
                : 0u;
        int hudRoom =
            static_cast<int>(g_maxLayers > 1 + panelRoom + inGameCount
                                 ? std::min<uint32_t>(g_maxLayers - 1 - panelRoom - inGameCount, hud::kMostQuads)
                                 : 0);
        // The stall guard (xr/LayerStall.h): the HUD on its one band quad for a while.
        if (g_stallGuard.Cut() && hudRoom > 1) hudRoom = 1;
        // vr-ui-layer: the VR UI window (xr/UiWindowLayer.h, UiWindowLayers above).
        g_uiWindowInGameLast = inGameCount > 0;
        UiWindowFrame uiWindow;
        UiWindowLayers(&uiWindow, views, viewCount, rendered && !cover, firstPerson && !diagnosticView && boot.hud && !inGameCount,
                       !firstPerson && g_maxLayers > 1 + panelRoom + inGameCount, hudRoom, screenLayer);
        const bool uiWindowPlay = uiWindow.play;
        const uint32_t uiWindowCount = uiWindow.count;
        const XrCompositionLayerBaseHeader* const* uiWindowLayers = uiWindow.layers;
        const XrCompositionLayerBaseHeader* uiWindowMenu = uiWindow.menu;
        // None while the seamless boot's black or fade is on (the fade does not dim them).
        const int hudCount = uiWindowPlay ? static_cast<int>(uiWindowCount)
                             : rendered && showVr && !diagnosticView && boot.hud && !inGameCount
                                 ? HudQuads(views, viewCount, hudQuads, hudRoom)
                                 : 0;
        const XrCompositionLayerBaseHeader* firstPersonLayers[3 + hud::kMostQuads + 3] = {
            reinterpret_cast<const XrCompositionLayerBaseHeader*>(&projection)};
        for (int i = 0; i < hudCount; ++i) {
            firstPersonLayers[1 + i] = uiWindowPlay ? uiWindowLayers[i]  // vr-ui-layer
                                                    : reinterpret_cast<const XrCompositionLayerBaseHeader*>(&hudQuads[i]);
        }
        // vr-ui-layer: the screen, the menu's UI over it, then the panel, the banner, the VR menu.
        const XrCompositionLayerBaseHeader* screenLayers[3 + 3 + 1] = {screenLayer, uiWindowMenu};
        const uint32_t screenBase = uiWindowMenu ? 2u : 1u;
        if (panel) {
            firstPersonLayers[1 + hudCount] =
                reinterpret_cast<const XrCompositionLayerBaseHeader*>(&panelQuad);
            screenLayers[screenBase] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&panelQuad);
        }
        if (banner) {
            const uint32_t at = panel ? 1u : 0u;
            firstPersonLayers[1 + hudCount + at] =
                reinterpret_cast<const XrCompositionLayerBaseHeader*>(&bannerQuad);
            screenLayers[screenBase + at] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&bannerQuad);
        }
        for (uint32_t i = 0; i < inGameCount; ++i) {
            firstPersonLayers[1 + hudCount + panelRoom + i] = inGameLayers[i];
            screenLayers[screenBase + panelRoom + i] = inGameLayers[i];
        }
        clock.Lap(looptiming::Stage::Layers);
        XrFrameEndInfo endInfo{XR_TYPE_FRAME_END_INFO};
        endInfo.displayTime = frameState.predictedDisplayTime;
        endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        endInfo.layerCount =
            rendered ? (firstPerson ? 1u + static_cast<uint32_t>(hudCount) : screenBase) + panelRoom + inGameCount
                     : 0u;
        endInfo.layers = rendered ? (firstPerson ? firstPersonLayers : screenLayers) : nullptr;
        XrCompositionLayerQuad coverQuad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const XrCompositionLayerBaseHeader* coverLayer = nullptr;
        // The VR main menu's realm (or the black) and its panel where the black went
        // (xr/MainMenuXr.h).
        const XrCompositionLayerBaseHeader* menuLayers[mainmenuxr::kMostLayers] = {};
        const uint32_t menuCount =
            boot.cover && XR_SUCCEEDED(locate) && viewCount >= 2
                ? mainmenuxr::Layers(views, g_space, FloorHeightMetres(),
                                     cover ? BlackCoverLayer(&coverQuad) : nullptr, menuLayers,
                                     std::min<uint32_t>(g_maxLayers, mainmenuxr::kMostLayers))
                : 0u;
        if (menuCount) {
            endInfo.layerCount = menuCount;
            endInfo.layers = menuLayers;
        } else if (cover) {
            // Only the black: no title, no menu, no loading screen, no HUD.
            coverLayer = BlackCoverLayer(&coverQuad);
            endInfo.layerCount = 1u;
            endInfo.layers = &coverLayer;
        }
        // The loading circle (xr/FadeSpinner.h) over the mod's own loading black: the black
        // quad (the boot's or fade::ToBlack's), or the vignette's fade of fade::ToBlack and the
        // boot. Never under the menu realm, never for the comfort fades or Kage-Kubi's. Last,
        // on top; drawn by the compositor, so it turns at the headset rate whatever the game does.
        XrCompositionLayerQuad spinnerQuad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const float loadingBlack =
            menuCount ? 0.0f
            : cover   ? 1.0f
                      : std::fmax(tsv::fade::Now(), seamless::FadeNow());
        const XrCompositionLayerBaseHeader* spinnerLayer = fadespinnerlayer::Frame(
            g_session, g_device, g_queue, g_swapchainFormat, g_exeDir, loadingBlack, &spinnerQuad);
        const XrCompositionLayerBaseHeader* spinnerLayers[3 + hud::kMostQuads + 3 + 1] = {};
        const bool spinner = spinnerLayer && endInfo.layerCount > 0 && endInfo.layerCount < g_maxLayers &&
                             endInfo.layerCount < std::size(spinnerLayers);
        if (spinner) {
            for (uint32_t i = 0; i < endInfo.layerCount; ++i) spinnerLayers[i] = endInfo.layers[i];
            spinnerLayers[endInfo.layerCount] = spinnerLayer;
            ++endInfo.layerCount;
            endInfo.layers = spinnerLayers;
        }
        layerstall::Set layerSet;
        if (spinner) layerSet.Add(layerstall::Kind::Spinner);
        if (menuCount) {
            layerSet.Add(layerstall::Kind::Menu, menuCount);
        } else if (cover) {
            layerSet.Add(layerstall::Kind::Cover);
        } else if (rendered) {
            if (firstPerson) {
                layerSet.Add(layerstall::Kind::Projection);
                if (uiWindowPlay) {  // vr-ui-layer
                    layerSet.Add(layerstall::Kind::UiWindow, uiWindowCount);
                } else {
                    layerSet.Add(layerstall::Kind::Hud, static_cast<uint32_t>(hudCount));
                }
            } else {
                layerSet.Add(layerstall::Kind::Screen);
                if (uiWindowMenu) layerSet.Add(layerstall::Kind::UiWindow);  // vr-ui-layer
            }
            if (panel) layerSet.Add(layerstall::Kind::Panel);
            if (banner) layerSet.Add(layerstall::Kind::Banner);
            layerSet.Add(layerstall::Kind::InGame, inGameCount);
        }
        // hud.txt snapshot: this frame's views and layers, for a snapshot recorded above.
        hudsnap::Layers(g_queue, g_space, views, XR_SUCCEEDED(locate) ? viewCount : 0u, endInfo.layers,
                        endInfo.layerCount, hudlayer::Chain());
        const uint64_t endStartUs = NowUs();
        const XrResult endResult = xrEndFrame(g_session, &endInfo);
        // A session that is gone is no answer about the images.
        const bool sessionGone = endResult == XR_ERROR_SESSION_LOST || endResult == XR_ERROR_INSTANCE_LOST ||
                                 endResult == XR_ERROR_SESSION_NOT_RUNNING;
        if (g_eyeKeeper.Ended(XR_SUCCEEDED(endResult) || sessionGone)) {
            Log("xr eyes: the runtime refused a frame sent with the images drawn before (%d): every frame is drawn "
                "from here on",
                static_cast<int>(endResult));
        }
        clock.Lap(looptiming::Stage::End);
        EndTick(layerSet, static_cast<uint32_t>(NowUs() - endStartUs), showVr && !diagnosticView);
        RefreshTick(waitUs, NowUs() - endStartUs);
        StarveTick(loopStart, acquired.why, showVr && !diagnosticView);
        // xr_capture.txt: this frame's layers, as the runtime got them, into the recording (its own
        // list, after xrEndFrame's own timing; the writer thread waits for it, never this one).
        xrcapture::Compose(g_space, views, XR_SUCCEEDED(locate) ? viewCount : 0u, frameState.predictedDisplayTime,
                           endInfo.layers, endInfo.layerCount);
        // The rows after xrEndFrame and the loop's timing (the next xrWaitFrame absorbs them):
        // the debug panel's drawing and copy (debug_panel.txt).
        xrFrame.rendered = rendered && XR_SUCCEEDED(endResult);
        xrFrame.pair = showVr && !diagnosticView && ShowingPair();
        xrFrame.reprojected = g_reproject;
        xrFrame.displayPeriodNs = static_cast<uint64_t>(frameState.predictedDisplayPeriod);
        xrFrame.eyeWidth = g_swapchainWidth;
        xrFrame.eyeHeight = g_swapchainHeight;
        feature::Table().Xr(xrFrame, feature::XrPoint::AfterEndFrame);
        static bool firstFrame = false;
        // The launcher lets go of the headset at the first image with the game in it (not the
        // mod's own clear before the game's first image).
        static bool toldReady = false;
        if (!toldReady && rendered && g_gameImageDrawn && XR_SUCCEEDED(endResult)) {
            toldReady = true;
            SignalLauncher(prompt::kXrReadyEvent);
        }
        if (!firstFrame && rendered && XR_SUCCEEDED(endResult)) {
            firstFrame = true;
            crash::Mark(progress::Stage::FirstXrFrame);
            crash::Reassert();
        }
        static XrResult lastEndResult = XR_SUCCESS;
        static uint32_t lastEndLayerCount = 0xFFFFFFFFu;
        static bool lastEndProjection = false;
        static bool lastEndCover = false;
        static layerstall::Set lastEndSet;
        if (endResult != lastEndResult || endInfo.layerCount != lastEndLayerCount ||
            firstPerson != lastEndProjection || cover != lastEndCover || layerSet != lastEndSet) {
            lastEndSet = layerSet;
            lastEndResult = endResult;
            lastEndLayerCount = endInfo.layerCount;
            lastEndProjection = firstPerson;
            lastEndCover = cover;
            Log("xr: layer %s", menuCount     ? "the menu realm or black, with the menu (the seamless boot)"
                                : cover       ? (fadeCover ? "black quad (fade::ToBlack)" : "black quad (the seamless boot)")
                                : firstPerson ? "projection (gameplay)"
                                              : "screen");
            char described[160];
            layerstall::Describe(layerSet, described, sizeof(described));
            Log("xr: endFrame result=%d layers=%u projection=%d %s", static_cast<int>(endResult),
                endInfo.layerCount, firstPerson ? 1 : 0, described);
        }

        static LARGE_INTEGER frequency{};
        static LARGE_INTEGER lastCounter{};
        static uint32_t frameCount = 0;
        if (!frequency.QuadPart) {
            QueryPerformanceFrequency(&frequency);
            QueryPerformanceCounter(&lastCounter);
        }
        ++frameCount;
        if (frameCount % 90 == 0) {
            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            const double elapsedMs =
                static_cast<double>(now.QuadPart - lastCounter.QuadPart) * 1000.0 /
                static_cast<double>(frequency.QuadPart);
            Log("xr: loop frame avg=%.2f ms (%.1f fps)", elapsedMs / 90.0,
                90000.0 / elapsedMs);
            lastCounter = now;
        }
        MenuHoldTick();
    }

    g_active.store(false, std::memory_order_relaxed);
    xrcapture::Shutdown();  // its copies, readbacks and writer, before the layers' swapchains go
    DestroyFloor();
    DestroyBlackCover();
    fadespinnerlayer::Destroy();
    uiwindowlayer::Destroy();  // vr-ui-layer
    mainmenuxr::Destroy();
    debugpanellayer::Destroy();
    if (g_space != XR_NULL_HANDLE) {
        xrDestroySpace(g_space);
        g_space = XR_NULL_HANDLE;
    }
    if (g_session != XR_NULL_HANDLE) {
        xrDestroySession(g_session);
        g_session = XR_NULL_HANDLE;
    }
    if (g_instance != XR_NULL_HANDLE) {
        xrDestroyInstance(g_instance);
        g_instance = XR_NULL_HANDLE;
    }
    Log("xr: session stopped");
}

}  // namespace

void Clash(blade::Guard guard, bool twoHands, float scale) {
    haptics::GuardFeel feel;
    feel.guard = guard;
    feel.twoHands = twoHands;
    haptics::Attack attack;
    attack.mass = std::isfinite(scale) && scale > 0.0f ? scale : 1.0f;
    ClashFelt(feel, attack);
}

void ClashFelt(const haptics::GuardFeel& guard, const haptics::Attack& attack) {
    if (guard.guard == blade::Guard::None) {
        return;
    }
    std::lock_guard lock(g_clashMutex);
    g_clashGuard = guard;
    g_clashAttack = attack;
    if (g_clashAttack.blockDamage < 0.0f && g_blockDamageTick != 0 &&
        GetTickCount64() - g_blockDamageTick <= kBlockDamageMs) {
        g_clashAttack.blockDamage = g_blockDamage;  // the game's, just before
    }
    const float weight = haptics::Weight(g_clashAttack);
    g_clashRing = haptics::Thud(haptics::ImpactRing(guard, weight), attack.push);
    QueryPerformanceCounter(&g_clashStart);
    static uint64_t logged = 0;
    if (GetTickCount64() - logged >= 250) {
        logged = GetTickCount64();
        Log("haptics: clash, %s, %.0f deg off, %.2f along, swing %.0f cm/s, %s: badness %.2f, "
            "weight %.2f (block damage %.1f): hit %.2f, ring %.2f for %.0f ms (push %.1f cm)",
            blade::Name(guard.guard), guard.off, guard.along, guard.swing,
            guard.twoHands ? "both hands" : "one hand", haptics::Badness(guard), weight,
            g_clashAttack.blockDamage, g_clashRing.hit, g_clashRing.strength,
            g_clashRing.length * 1000.0f, attack.push);
    }
}

void NoteBlockDamage(float amount) {
    if (!(amount >= 0.0f) || !std::isfinite(amount)) {
        return;
    }
    std::lock_guard lock(g_clashMutex);
    g_blockDamage = amount;
    g_blockDamageTick = GetTickCount64();
    // A clash that began just now, without it: as heavy as the game says, if heavier.
    if (g_clashStart.QuadPart != 0 && g_clashAttack.blockDamage < 0.0f &&
        ClashAge() * 1000.0f <= static_cast<float>(kBlockDamageMs)) {
        const float was = haptics::Weight(g_clashAttack);
        g_clashAttack.blockDamage = amount;
        const float weight = haptics::Weight(g_clashAttack);
        if (weight > was) {
            const clash::Ring ring = haptics::Thud(haptics::ImpactRing(g_clashGuard, weight), g_clashAttack.push);
            g_clashRing.strength = ring.strength;
            g_clashRing.fade = ring.fade;
            g_clashRing.length = ring.length;  // the hit is already felt
        }
    }
}

void DamageTaken(float amount, float most) {
    if (!(amount > 0.0f) || !std::isfinite(amount)) {
        return;
    }
    g_damageMost.store(most, std::memory_order_relaxed);
    float was = g_damageAmount.load(std::memory_order_relaxed);
    while (!g_damageAmount.compare_exchange_weak(was, was + amount, std::memory_order_relaxed)) {
    }
}

void HitPulse(float strength) {
    g_hitTail.store(0.0f, std::memory_order_relaxed);
    g_hitPulse.store(strength, std::memory_order_relaxed);
}

void PunchPulse(int hand, float strength) {
    if (hand < 0 || hand > 1 || !(strength > 0.0f)) {
        return;
    }
    std::atomic<float>& pulse = g_punchPulse[hand];
    float was = pulse.load(std::memory_order_relaxed);
    while (strength > was &&
           !pulse.compare_exchange_weak(was, strength, std::memory_order_relaxed)) {
    }
}

void HitLanded(float share, bool kill) {
    const haptics::HitFeel feel = haptics::Landed(share, kill);
    g_hitTail.store(feel.tail.amplitude, std::memory_order_relaxed);
    g_hitPulse.store(feel.hit.amplitude, std::memory_order_relaxed);
}

void OffHandTick(float strength, unsigned ms) {
    g_offTickMs.store(ms, std::memory_order_relaxed);
    g_offTick.store(strength, std::memory_order_relaxed);
}

void CuePulse(float strength, unsigned ms, haptics::Category category) {
    g_cueMs.store(ms, std::memory_order_relaxed);
    g_cueCategory.store(static_cast<int>(category), std::memory_order_relaxed);
    g_cuePulse.store(strength, std::memory_order_relaxed);
}

void TickPulse(float strength, haptics::Category category) {
    // The strongest of those since the hands last buzzed.
    std::atomic<float>& tick =
        category == haptics::Category::Contact ? g_contactTick : g_tickPulse;
    float was = tick.load(std::memory_order_relaxed);
    while (strength > was &&
           !tick.compare_exchange_weak(was, strength, std::memory_order_relaxed)) {
    }
}

void SetHaptics(const haptics::Settings& settings) {
    const haptics::Settings was = HapticSettings();
    g_hapticsOn.store(settings.on, std::memory_order_relaxed);
    g_hapticsGain[0].store(haptics::ValidGain(settings.contact), std::memory_order_relaxed);
    g_hapticsGain[1].store(haptics::ValidGain(settings.impact), std::memory_order_relaxed);
    g_hapticsGain[2].store(haptics::ValidGain(settings.damage), std::memory_order_relaxed);
    const haptics::Settings now = HapticSettings();
    if (was.on != now.on || was.contact != now.contact || was.impact != now.impact ||
        was.damage != now.damage) {
        Log("haptics: combat %s: contact %.2f, impact %.2f, damage %.2f (haptics.txt); "
            "telegraphs never",
            now.on ? "ON" : "off", now.contact, now.impact, now.damage);
    }
}

void SetBow(const vrbow::Config& config) {
    std::lock_guard lock(g_vrBowMutex);
    g_vrBowConfig = config;
    g_vrBowOn.store(config.on, std::memory_order_relaxed);
}

vrbow::Config BowConfig() {
    std::lock_guard lock(g_vrBowMutex);
    return g_vrBowConfig;
}

vrbow::DrawOutput BowDraw(uint64_t* tick) {
    std::lock_guard lock(g_vrBowMutex);
    *tick = g_vrBowDrawTick;
    return g_vrBowDraw;
}

void SetBowGrips(const bowgrips::Config& config) {
    std::lock_guard lock(g_vrBowMutex);
    g_bowGripConfig = config;
}

bowgrips::Config BowGripConfig() {
    std::lock_guard lock(g_vrBowMutex);
    return g_bowGripConfig;
}

void SetBowReach(const bowgrips::Reaches& reach) {
    std::lock_guard lock(g_vrBowMutex);
    g_bowReach = reach;
    g_bowReachTick = GetTickCount64();
}

void NoteBowLaunch() {
    g_bowLaunches.fetch_add(1, std::memory_order_acq_rel);
}

void SetBowLaunchWatched(bool watched) {
    g_bowLaunchWatched.store(watched, std::memory_order_relaxed);
}

void SetGadgets(const torsogadgets::Config& config) {
    std::lock_guard lock(g_gadgetMutex);
    g_gadgetConfig = config;
}

torsogadgets::Config GadgetConfig() {
    std::lock_guard lock(g_gadgetMutex);
    return g_gadgetConfig;
}

void SetGadgetReach(const torsogadgets::Reaches& reach) {
    std::lock_guard lock(g_gadgetMutex);
    g_gadgetReach = reach;
    g_gadgetReachTick = GetTickCount64();
}

uint64_t GadgetPress(torsogadgets::Item* item) {
    const uint64_t tick = g_gadgetPressTick.load(std::memory_order_acquire);
    *item = static_cast<torsogadgets::Item>(g_gadgetPressItem.load(std::memory_order_relaxed));
    return tick;
}

void SetMapScrollMode(int mode) {
    g_mapScrollMode.store(mode, std::memory_order_relaxed);
}

int MapScrollMode() {
    return g_mapScrollMode.load(std::memory_order_relaxed);
}

int MapScrollSide() {
    return mapscroll::TakingHand(static_cast<mapscroll::Mode>(MapScrollMode()));
}

void SetMapScrollReach(float scrollCm, float gadgetCm) {
    g_mapScrollCm.store(scrollCm, std::memory_order_relaxed);
    g_mapScrollGadgetCm.store(gadgetCm, std::memory_order_relaxed);
    g_mapScrollTick.store(GetTickCount64(), std::memory_order_relaxed);
}

bool MapScrollHeld() {
    return g_mapScrollHeld.load(std::memory_order_relaxed);
}

void SetFocusGrip(bool on, int end) {
    g_focusGripOn.store(on, std::memory_order_relaxed);
    g_focusEnd.store(end, std::memory_order_relaxed);
}

int FocusGripHand() {
    return g_focusHand.load(std::memory_order_relaxed);
}

void AskGameMap(const char* who) {
    g_mapAsk.store(who ? who : "asked", std::memory_order_release);
}

bool MapOpening() {
    return g_mapOpening.load(std::memory_order_relaxed);
}

int MultiHeld(int hand, multihold::Kind* kind) {
    if (kind) *kind = multihold::Kind::None;
    if (hand < 0 || hand > 1) {
        return 0;
    }
    const int kunai = g_multiKunai[hand].load(std::memory_order_relaxed);
    const int arrows = g_multiArrows[hand].load(std::memory_order_relaxed);
    if (kunai > 0) {
        if (kind) *kind = multihold::Kind::Kunai;
        return kunai;
    }
    if (arrows > 0) {
        if (kind) *kind = multihold::Kind::Arrow;
        return arrows;
    }
    return 0;
}

torsogadgets::Item GadgetHeld(int hand) {
    if (hand < 0 || hand > 1) {
        return torsogadgets::Item::None;
    }
    return static_cast<torsogadgets::Item>(g_gadgetHeld[hand].load(std::memory_order_relaxed));
}

GadgetThrow LastGadgetThrow() {
    std::lock_guard lock(g_gadgetMutex);
    return g_gadgetThrow;
}

void SetBowSteer(float x, float y) {
    g_bowSteer[0].store(x, std::memory_order_relaxed);
    g_bowSteer[1].store(y, std::memory_order_relaxed);
    g_bowSteerTick.store(GetTickCount64(), std::memory_order_release);
}

void TouchBuzz(int hand, float strength) {
    if (hand >= 0 && hand < 2) {
        g_touchBuzz[hand].store(strength, std::memory_order_relaxed);
        g_touchBuzzTick[hand].store(GetTickCount64(), std::memory_order_relaxed);
    }
}

namespace {

// xr_runtime.txt, from the launcher: the OpenXR loader reads XR_RUNTIME_JSON from this
// process when the instance is made, so this has to come before that.
void UseChosenRuntime() {
    std::ifstream file(g_exeDir + modswitch::kRuntimeFile, std::ios::binary);
    if (!file) {
        Log("xr: the runtime that Windows has as active is used");
        return;
    }
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    const std::string path = modswitch::RuntimePath(text);
    std::wstring wide;
    if (!path.empty()) {
        const int size = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
        if (size > 1) {
            wide.resize(static_cast<size_t>(size));
            MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), size);
            wide.resize(static_cast<size_t>(size) - 1);
        }
    }
    if (wide.empty() || GetFileAttributesW(wide.c_str()) == INVALID_FILE_ATTRIBUTES) {
        Log("xr: %ls has no runtime that exists, so the one Windows has as active is used",
            modswitch::kRuntimeFile);
        return;
    }
    SetEnvironmentVariableW(L"XR_RUNTIME_JSON", wide.c_str());
    Log("xr: the runtime chosen in the launcher is used: %s", path.c_str());
}

}  // namespace

void Start() {
    if (g_running.exchange(true)) {
        return;
    }
    wchar_t exePath[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH)) {
        g_exeDir = exePath;
        const size_t slash = g_exeDir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            g_exeDir.resize(slash + 1);
        }
    }
    UseChosenRuntime();
    input::Start();
    probe::SetPresentCallback(&OnGameFrame);
    upscale::SetGamePacer(&PaceOnce);
    // The feature table's XR rows (docs/FEATURE-BASE.md P6, InstallStage::XrThread): before the
    // thread that runs them, whether the camera hooks went in or not (their calls ran in every
    // XR frame before P6). They hook nothing; the table removes them at the camera's Stop.
    {
        feature::InstallCtx install;
        install.base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        install.dir = g_exeDir;
        install.stage = feature::InstallStage::XrThread;
        std::vector<std::string> refused;
        const int installed = feature::Table().InstallAll(install, &refused);
        for (const std::string& n : refused) Log("features: %s: NOT installed (its Install said no)", n.c_str());
        Log("features: %d installed from the table for the XR thread", installed);
    }
    g_thread = std::thread(ThreadMain);
}

void Stop() {
    if (!g_running.exchange(false)) {
        return;
    }
    probe::SetPresentCallback(nullptr);
    upscale::SetGamePacer(nullptr);
    if (g_thread.joinable()) {
        g_thread.join();
    }
    input::Stop();
}

bool Active() {
    return g_active.load(std::memory_order_relaxed);
}

float HeadYawDegrees() {
    return g_yaw.load(std::memory_order_relaxed);
}

float HeadPitchDegrees() {
    return g_pitch.load(std::memory_order_relaxed);
}

bool StereoEnabled() {
    return g_stereo.load(std::memory_order_relaxed) && g_active.load(std::memory_order_relaxed);
}

int CurrentEye() {
    return g_currentEye.load(std::memory_order_relaxed) & 1;
}

float StereoToeDegrees() {
    return g_stereoToe.load(std::memory_order_relaxed);
}

float StereoHalfIpd() {
    return g_stereoHalfIpd.load(std::memory_order_relaxed);
}

void SetStereoToe(float degrees) {
    g_stereoToe.store(degrees, std::memory_order_relaxed);
}

void SetStereoHalfIpd(float centimetres) {
    g_stereoHalfIpd.store(centimetres, std::memory_order_relaxed);
}

void SetReachScale(float scale) {
    g_reachScale.store(std::isfinite(scale) && scale > 0.0f ? scale : 1.0f,
                       std::memory_order_relaxed);
}

float ReachScale() { return g_reachScale.load(std::memory_order_relaxed); }

bool RawHandPose(int hand, float position[3]) {
    if (hand < 0 || hand > 1 || !g_handPoseEver[hand] ||
        !g_handPoseValid[hand].load(std::memory_order_relaxed)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        position[i] = g_handRaw[hand][i].load(std::memory_order_relaxed);
    }
    return true;
}

float FloorHeightMetres() { return g_floorHeight.load(std::memory_order_relaxed); }

bool GameInPlay() {
    const uint64_t tick = g_inPlayTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

uint64_t BPressTick() { return g_dodgeTick.load(std::memory_order_relaxed); }

void SetCalibrationPrompt(const prompt::View& view, const prompt::Panel& panel) {
    std::lock_guard lock(g_promptMutex);
    g_promptView = view;
    g_promptPanel = panel;
    g_promptTick = GetTickCount64();
}

void CueHands(float strength, uint64_t durationNs) {
    g_cueNs.store(durationNs, std::memory_order_relaxed);
    g_cueStrength.store(strength, std::memory_order_relaxed);
}

bool HandPose(int hand, float position[3], float orientation[4]) {
    if (hand < 0 || hand > 1 || !g_handPoseEver[hand]) {
        return false;
    }
    position[0] = g_handPosition[hand][0].load(std::memory_order_relaxed);
    position[1] = g_handPosition[hand][1].load(std::memory_order_relaxed);
    position[2] = g_handPosition[hand][2].load(std::memory_order_relaxed);
    orientation[0] = g_handOrientation[hand][0].load(std::memory_order_relaxed);
    orientation[1] = g_handOrientation[hand][1].load(std::memory_order_relaxed);
    orientation[2] = g_handOrientation[hand][2].load(std::memory_order_relaxed);
    orientation[3] = g_handOrientation[hand][3].load(std::memory_order_relaxed);
    return true;
}

bool HeadPose(float position[3], float orientation[4]) {
    if (!g_headPoseValid.load(std::memory_order_relaxed)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        position[i] = g_headPosition[i].load(std::memory_order_relaxed);
    }
    for (int i = 0; i < 4; ++i) {
        orientation[i] = g_headOrientation[i].load(std::memory_order_relaxed);
    }
    return true;
}

bool HeadPositionOffset(float offset[3]) {
    if (!g_headPoseValid.load(std::memory_order_relaxed) || !g_headCentered) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        offset[i] = g_headPosition[i].load(std::memory_order_relaxed) - g_headCenter[i];
    }
    return true;
}

bool LatestHead(cameramath::HeadSample* out) {
    const uint64_t tick = g_headPoseTick.load(std::memory_order_relaxed);
    if (!out || !tick || GetTickCount64() - tick > 250) {
        return false;
    }
    for (int attempt = 0; attempt < 4; ++attempt) {
        const uint32_t first = g_headSeq.load(std::memory_order_acquire);
        if (first == 0 || (first & 1u)) {
            continue;
        }
        const cameramath::HeadSample copy = g_headSample;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (g_headSeq.load(std::memory_order_relaxed) == first) {
            *out = copy;
            return true;
        }
    }
    return false;
}

bool FloatingUiOn() {
    return g_floatingUi.load(std::memory_order_relaxed);
}

bool ImmersiveWanted() {
    return g_active.load(std::memory_order_relaxed) &&
           g_immersive.load(std::memory_order_relaxed);
}

void RequestRecenter() {
    g_recenterCount.fetch_add(1, std::memory_order_relaxed);
}

uint64_t RecenterCount() {
    return g_recenterCount.load(std::memory_order_relaxed);
}

bool PlayerMoving() {
    const uint64_t now = GetTickCount64();
    const uint64_t moved = g_moveTick.load(std::memory_order_relaxed);
    const uint64_t dodged = g_dodgeTick.load(std::memory_order_relaxed);
    return (moved != 0 && now - moved <= 100) || (dodged != 0 && now - dodged <= 1000);
}

bool GadgetHasGrip(int hand) {
    if (hand < 0 || hand >= 2) {
        return false;
    }
    if (g_gadgetGrip[hand].load(std::memory_order_relaxed)) {
        return true;
    }
    // Within a gadget's reach now (the press that starts here is the gadget's).
    namespace tg = torsogadgets;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_gadgetMutex);
    if (!g_gadgetConfig.on || g_gadgetReachTick == 0 || now - g_gadgetReachTick > 200 ||
        !g_gadgetReach.known || g_gadgetReach.busy[hand] || g_gadgetReach.swordFirst[hand] ||
        !g_gadgetReach.settled[hand]) {
        return false;  // the sword's (bout 71: the hilt lost presses to the bombs)
    }
    for (int i = 0; i < tg::kItems; ++i) {
        const float d = g_gadgetReach.distance[hand][i];
        if (tg::kPlaces[i].built && d >= 0.0f && d <= g_gadgetConfig.reach) {
            return true;
        }
    }
    return false;
}

bool AimInGrip(int hand, float out[3]) {
    if (hand < 0 || hand > 1 || !g_aimInGripKnown[hand].load(std::memory_order_relaxed)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = g_aimInGrip[hand][k].load(std::memory_order_relaxed);
    }
    return true;
}

bool GripHeld(int hand) {
    if (hand < 0 || hand > 1) {
        return false;
    }
    const uint64_t tick = g_gripTick[hand].load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

float GripValue(int hand) {
    if (hand < 0 || hand > 1) {
        return -1.0f;
    }
    const uint64_t tick = g_gripValueTick[hand].load(std::memory_order_relaxed);
    if (tick == 0 || GetTickCount64() - tick > 200) {
        return -1.0f;
    }
    return g_gripValue[hand].load(std::memory_order_relaxed);
}

bool SenseFixes() { return g_senseFixes.load(std::memory_order_relaxed); }

int DrawHand() { return g_drawHand.load(std::memory_order_relaxed); }

bool ArmSprintDriving() {
    const uint64_t tick = g_armSprintTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 300;
}

bool FistGripHeld(int hand) {
    if (hand < 0 || hand > 1) {
        return false;
    }
    const uint64_t tick = g_fistGripTick[hand].load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

void SetFistGate(const handtohand::Settings& settings, bool on, const bool empty[2]) {
    std::lock_guard lock(g_fistGateMutex);
    g_fistGateSettings = settings;
    g_fistGateOn = on;
    g_fistGateEmpty[0] = empty[0];
    g_fistGateEmpty[1] = empty[1];
    g_fistGateFeedTick = GetTickCount64();
}

FistStance FistGateNow() {
    FistStance s;
    const uint64_t tick = g_fistGateTick.load(std::memory_order_relaxed);
    if (tick == 0 || GetTickCount64() - tick > 200) {
        return s;  // the XR thread stopped: no stance
    }
    s.gate = g_fistGateKnown.load(std::memory_order_relaxed);
    s.stance = s.gate && g_fistStance.load(std::memory_order_relaxed);
    s.fist[0] = g_fistClosedGate[0].load(std::memory_order_relaxed);
    s.fist[1] = g_fistClosedGate[1].load(std::memory_order_relaxed);
    s.punch[0] = s.gate && g_fistPunchGate[0].load(std::memory_order_relaxed);
    s.punch[1] = s.gate && g_fistPunchGate[1].load(std::memory_order_relaxed);
    return s;
}

bool SignPose(int side, int* shape) {
    if (side < 0 || side > 1) return false;
    *shape = g_signPoseShape[side].load(std::memory_order_relaxed);
    const uint64_t tick = g_signPoseTick.load(std::memory_order_relaxed);
    return g_signPoseActive[side].load(std::memory_order_relaxed) && tick != 0 &&
           GetTickCount64() - tick <= 200;  // the XR thread stopped: not for long
}

bool HandSignsMuteFists() {
    if (g_signsMute.load(std::memory_order_relaxed)) return true;
    const uint64_t tick = g_signsMuteTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;  // the XR thread stopped: not for long
}

bool TriggerHeld(int hand) {
    if (hand < 0 || hand > 1) {
        return false;
    }
    const uint64_t tick = g_triggerTick[hand].load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

bool BowGripHeld() {
    const uint64_t bow = g_bowGripTick.load(std::memory_order_relaxed);
    return bow != 0 && GetTickCount64() - bow <= 200;
}

bool LeftStickHeld() {
    const uint64_t tick = g_stickClickTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

bool RightStickHeld() {
    const uint64_t tick = g_rightClickTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 300;
}

bool LeftStickTouched() {
    const uint64_t tick = g_stickTouchTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

bool LeftThumbSense(int* down, bool* onStick) {
    const uint64_t tick = g_leftThumbTick.load(std::memory_order_relaxed);
    const bool fresh = tick != 0 && GetTickCount64() - tick <= 200;
    *down = fresh ? g_leftThumbDown.load(std::memory_order_relaxed) : -1;
    *onStick = fresh && g_leftThumbOnStick.load(std::memory_order_relaxed);
    return fresh;
}

bool LeftThumbSensors(int* rest, int* stickTouch, float* stick) {
    const uint64_t tick = g_thumbSensorTick.load(std::memory_order_relaxed);
    const bool fresh = tick != 0 && GetTickCount64() - tick <= 200;
    *rest = fresh ? g_leftRestSensor.load(std::memory_order_relaxed) : -1;
    *stickTouch = fresh ? g_leftStickSensor.load(std::memory_order_relaxed) : -1;
    *stick = fresh ? g_leftStickAmount.load(std::memory_order_relaxed) : 0.0f;
    return fresh;
}

float LeftStickUp() {
    const uint64_t tick = g_thumbSensorTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200 ? g_leftStickUp.load(std::memory_order_relaxed) : 0.0f;
}

bool StowAsked() {
    const uint64_t tick = g_stowTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 6000;
}

uint64_t StartPressTick() {
    return g_startPress.load(std::memory_order_relaxed);
}

uint64_t YPressTick() {
    return g_yPress.load(std::memory_order_relaxed);
}

bool LeftTriggerHeld() {
    const uint64_t now = GetTickCount64();
    const uint64_t tick = g_leftTriggerTick.load(std::memory_order_relaxed);
    const uint64_t bow = g_bowGripTick.load(std::memory_order_relaxed);
    return (tick != 0 && now - tick <= 200) || (bow != 0 && now - bow <= 200);
}

void SetSword(const SwordState& sword) {
    std::lock_guard lock(g_swordMutex);
    g_sword = sword;
    g_swordTick = GetTickCount64();
}

void SetRideSteer(float horse, float view, bool byStick) {
    const bool known = std::isfinite(horse) && std::isfinite(view);
    g_rideSteer.store(known ? cameramath::WrapRadians(horse - view) : NAN,
                      std::memory_order_relaxed);
    g_rideHorse.store(horse, std::memory_order_relaxed);
    g_rideView.store(view, std::memory_order_relaxed);
    g_rideByStick.store(byStick, std::memory_order_relaxed);
    g_rideSteerTick.store(known ? GetTickCount64() : 0, std::memory_order_release);
}

void SetSteerTuning(const SteerTuning& tuning) {
    std::lock_guard lock(g_steerMutex);
    g_steerTuning = tuning;
}

bool RideHeading(float* aim) {
    const uint64_t tick = g_rideAimTick.load(std::memory_order_acquire);
    *aim = g_rideAim.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

void SetAutoMountSeen(const automount::Seen& seen) {
    std::lock_guard lock(g_autoSeenMutex);
    g_autoSeen = seen;
    g_autoSeenTick = GetTickCount64();
}

void SetReinPose(const reins::Pose& pose) {
    std::lock_guard lock(g_reinMutex);
    g_reinPose = pose;
    g_reinPoseTick = GetTickCount64();
}

bool ReinHeld(int hand) {
    if (hand < 0 || hand > 1) {
        return false;
    }
    const uint64_t tick = g_reinHeldTick[hand].load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

void SetRide(bool riding, float speed) {
    g_rideSpeed.store(speed, std::memory_order_relaxed);
    g_rideTick.store(riding ? GetTickCount64() : 0, std::memory_order_release);
}

int HorsePull() {
    return g_horsePull.load(std::memory_order_relaxed);
}

bool PlayerPushing() {
    const uint64_t moved = g_moveTick.load(std::memory_order_relaxed);
    return moved != 0 && GetTickCount64() - moved <= 100;
}

bool PushAngle(float* angle) {
    *angle = g_moveAngle.load(std::memory_order_relaxed);
    return PlayerPushing();
}

bool PlayerDodged() {
    const uint64_t tick = g_dodgeTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 1500;
}

bool SmoothTurning() {
    const uint64_t tick = g_turnTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 250;
}

float TurnPush() {
    const uint64_t tick = g_turnTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 100 ? g_turnPush.load(std::memory_order_relaxed)
                                                       : 0.0f;
}

bool PlayerTurning() {
    const uint64_t snapped = g_snapTick.load(std::memory_order_relaxed);
    return SmoothTurning() || (snapped != 0 && GetTickCount64() - snapped <= 250);
}

void NoteViewSnap() {
    g_viewSnapFadeWanted.store(true, std::memory_order_relaxed);
    g_viewSnapTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void WantViewSnapFade() {
    g_viewSnapFadeWanted.store(true, std::memory_order_relaxed);
}

float TakeSnapTurn() {
    const float turn = g_snapPending.exchange(0.0f, std::memory_order_relaxed);
    const uint64_t tick = g_snapPendingTick.load(std::memory_order_relaxed);
    // A snap the camera hook did not take soon (a menu opened at once) is dropped.
    return tick != 0 && GetTickCount64() - tick <= 500 ? turn : 0.0f;
}

float HalfIpdMetres() {
    return g_halfIpd.load(std::memory_order_relaxed);
}

void ShownCounts(uint64_t* frames, uint64_t* pairs) {
    *frames = g_shownVr.load(std::memory_order_relaxed);
    *pairs = g_shownPairs.load(std::memory_order_relaxed);
}

bool EyeTangents(int eye, float tan[4]) {
    if (eye < 0 || eye > 1) return false;
    for (int i = 0; i < 4; ++i) tan[i] = g_eyeTan[eye][i].load(std::memory_order_relaxed);
    return tan[1] - tan[0] > 1.0e-3f && tan[2] - tan[3] > 1.0e-3f;
}

bool HeadsetTangents(float* tanH, float* tanV) {
    *tanH = g_needTanH.load(std::memory_order_relaxed);
    *tanV = g_needTanV.load(std::memory_order_relaxed);
    return *tanH > 0.0f && *tanV > 0.0f;
}

uint64_t HeadPoseTickMs() {
    return g_headPoseTick.load(std::memory_order_relaxed);
}

uint64_t HandPoseTickMs(int hand) {
    if (hand < 0 || hand > 1) {
        return 0;
    }
    return g_handPoseTick[hand].load(std::memory_order_relaxed);
}

uint64_t SessionEpoch() {
    return g_sessionEpoch.load(std::memory_order_relaxed);
}

bool CutsceneDetected() {    return g_letterbox.load(std::memory_order_relaxed);
}

void NoteCutsceneEyes() {
    g_cutsceneEyesTick.store(GetTickCount64(), std::memory_order_relaxed);
    if (!g_cutsceneFadeWanted.exchange(true, std::memory_order_relaxed)) {
        Log("vignette: wanted for the fade into Jin's eyes in cutscenes");
    }
}

// The war horn and the gesture guard (see g_hornHands).
void NoteHornHands(uint8_t hands) {
    g_hornHands.store(hands & gestureguard::kBoth, std::memory_order_relaxed);
    g_hornHandsAt.store(GetTickCount64(), std::memory_order_release);
}

int HornHeldOffBy() { return g_hornHeldBy.load(std::memory_order_relaxed); }

int HornThumbDown(int side) {
    return side == 0 || side == 1 ? g_hornThumb[side].load(std::memory_order_relaxed) : -1;
}

}  // namespace tsv::xr


