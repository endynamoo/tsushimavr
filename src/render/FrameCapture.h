#pragma once

#include <cstdint>

#include "game/CameraMath.h"
#include "game/WeaponFinder.h"
#include "render/BoltMath.h"
#include "render/GadgetMeshData.h"
#include "render/FgShadowHold.h"
#include "render/GlowMath.h"
#include "render/PairPick.h"
#include "render/FlameMath.h"
#include "render/PaperMath.h"
#include "render/RealmMath.h"
#include "render/SparkMath.h"
#include "xr/FloatingUi.h"

struct ID3D12CommandQueue;
struct ID3D12DescriptorHeap;
struct ID3D12Device;
struct ID3D12Resource;

namespace tsv::capture {

// The camera one game image was rendered with. `vr` is false for images the game
// framed itself (menus, cutscenes); those belong on the virtual screen.
struct RenderedView {
    bool vr = false;
    // Why it is not shown from the head, for the floating UI's switch and its log. An image
    // with no record of the camera at all is a menu, the map or a loading screen.
    floatui::Why why = floatui::Why::NoCamera;
    cameramath::HeadSample head;
    float tanH = 0.0f;  // half-angle tangents of the rendered frustum
    float tanV = 0.0f;
    float aspect = 0.0f;  // shape of the 3D view's region in the window
    float nearCm = 0.0f;  // the view's near plane when posed (ViewNear.h), cm; 0 = unknown
    uint64_t pair = 0;    // stereo pair number, 0 = mono
    int eye = 0;          // 0 left, 1 right; only meaningful when pair != 0
    glow::Glow scabbard;  // its highlight, where it is in this image
    glow::Glow gadget;    // the torso gadget a hand is near or holds (torso_gadgets.txt)
    // The dropped weapons and scabbards (no_highlight.txt turns them off), and the markers over
    // them (weapon_finder.txt, game/WeaponFinder.h).
    glow::Glow dropped[finder::kMost];
    glow::Glow markers[finder::kMost];
    // Ki sense's marks over the enemies near (ki_levels.txt, game/KiSense.h): up, down or even, each
    // enemy at the same place while it stays marked; and the Ki written over a close one's mark, a glow
    // a digit, 3 a mark at kiDigits[3 * its place]. 8 and 24: KiSense.h kMostMarks and
    // kDigitsPerMark (CameraProbe.cpp checks them; this header stays light).
    glow::Glow kiMarks[8];
    glow::Glow kiDigits[24];
    glow::Glow mount;     // his horse's reins at the saddle, on foot: grab there to get on
    gadgetmesh::Shown meshes;  // the torso gadgets' meshes, on the body or in a hand
    sparks::Shown sparks;  // of the last block, where they are in this image
    flame::Shown flame;    // Chi-Homura's own fire (render/FlameMath.h), in this image
    // The Spirit school's lights with the flame's painter (game/jutsu): 0 Gofu's talismans
    // (GofuGame.h WardScene), 1 Hitodama's soul flames (HitodamaGame.h SoulScene).
    flame::Shown spirit[2];
    paper::Shown paper;    // Gofu's talismans as paper (render/PaperMath.h; GofuGame.h WardPapers)
    // The onryō's arts (game/OnibiGame.h, TsukumoGame.h; docs/JUTSU-TREE.md wave A3), each its own
    // ramp: Onibi's ghost fire (the ball, its trail, its burst) and Tsukumo's spirit light (a wisp at
    // each spirit kunai, a hit's flash). The spirit kunai themselves are in `meshes`.
    flame::Shown jutsuFire;
    flame::Shown jutsuSpirit;
    bolt::Shown bolt;      // Ikazuchi's lightning (render/BoltMath.h), in this image
    realm::Shown realm;    // Kanashibari's Shura realm (render/RealmMath.h): the ink, the red, the crows
    // fsr_framegen.txt (render/FsrFrameGen.h): the game camera this image was drawn with (the
    // pose's rows: forward, left, up, position in cm) and when it was posed (QueryPerformanceCounter).
    bool cameraKnown = false;
    float camera[16] = {};
    int64_t cameraQpc = 0;
    // game_fg.txt shadow_hold= (render/FgShadowHold.h): his feet, head and hands and the sun's
    // direction as this image is drawn, for the patch of his shadow in the eye's made frame.
    fgshadow::Caster caster;
};

struct Frame {
    int slot = -1;  // SRV index in the heap passed to Acquire; -1 = no image yet
    uint32_t width = 0;
    uint32_t height = 0;
    uint64_t sequence = 0;
    // The game's UI target from just before its UI pass (render/HudSplit.h) at SRV index
    // kSlots + slot in the heap passed to Acquire, and from just after it at 2 * kSlots + slot,
    // for the HUD's quads. False when there was no such pair: the HUD then uses the key.
    bool beforeUi = false;
    // The split is working but this image has no pair (the game drew no HUD, or a copy was
    // missed): the HUD's quads show nothing at all, never the world through the key.
    bool hudNothing = false;
    // The slot holds the world without the UI (HudSplitRules.h CleanWorld): the eyes may get
    // the UI pass's own pixels drawn over it again, out of a fight (xr/WorldUi.h).
    bool clean = false;
    // The hit tint guard (render/HudTint.h) for this image's HUD: the tint's colour, and 1 while
    // a tint the game draws in its UI pass (the low-health vignette) is kept out of the quads.
    float tint[4] = {};
    // With the hit tint guard on: a see-through grey UI over a coloured world (the hit's red
    // flash, drawn before the UI pass) is kept grey on the quads (xr/HudLayout.h NeutralUi).
    bool neutralUi = false;
    bool depth = false;  // the game's main depth of the same frame is in SlotDepth (native stereo)
    // fsr_framegen.txt (render/FsrFrameGenGame.h): the ticket of this eye's FSR dispatch before
    // its present (its motion vectors and depth copied there); 0: none.
    uint64_t fgTicket = 0;
    // game-fg (render/GameFrameGenGame.h): the ticket of this eye's made frame from the game's own
    // frame generation (its generation ran with this image, on the same fence); 0: none.
    uint64_t fgGame = 0;
    RenderedView view;
};

inline constexpr int kSlots = 8;

// Game present thread. Copies the current backbuffer into a free slot on the
// queue that presents it, so the copy is ordered after the frame's own rendering.
// Never waits: with no free slot the frame is skipped and counted.
void Submit(ID3D12Resource* backbuffer, ID3D12CommandQueue* presentQueue,
            const RenderedView& view, uint64_t presentFrame);

// Any thread. On, Submit also draws the sparks of a block in the window itself, after the
// copy, so that recordings of the window have them, and the headset has them only once.
void SetWindowSparks(bool on);
// eye_tag.txt: a 16 px square in the window's top left corner says which eye each image is
// (black the left, white the right), so a recording can be cut to one eye exactly (the game
// draws the eyes on alternate images: AER).
void SetEyeTag(bool on);
// controller_overlay.txt: a Touch controller in each lower corner of the window, with what the
// player presses filled in (render/ControllerOverlay.h, docs/CONTROLLER-OVERLAY.md). Never in
// the headset: drawn after the copy for the eyes, the same on every image.
void SetControllerOverlay(bool on);
bool ControllerOverlayOn();
// XR thread: the controllers as it read them (controlleroverlay::Pack); older than 250 ms is
// shown as nothing read (outlines only).
void SetControllerInputs(uint64_t packed);

// Any thread (the XR thread's MakePipelines, after the headset's own overlays). Until then
// the window's sparks and meshes are not made: their pipelines would otherwise be compiled on
// the game's thread before the headset's, or while one of those is made.
void AllowWindowPainters();

// XR thread. Returns the newest finished image for each eye (0 left, 1 right) and
// holds those slots until the next call. A mono image fills both entries. A stereo
// image is returned only with its partner from the same pair, so the eyes never
// come from different head poses. The caller's GPU work on the previously returned
// slots must be complete. Repeats the held images when nothing newer is ready. The heap
// has 3 * kSlots descriptors: the images, then the UI target from before the UI pass, then
// the UI target from after it.
// What one Acquire found (for the XR thread's starve log, xr/LoopTiming.h).
struct AcquireInfo {
    pairpick::Why why = pairpick::Why::Nothing;
    uint32_t lockWaitUs = 0;  // waiting for the game thread's hold on the slots
};
bool Acquire(ID3D12Device* device, ID3D12DescriptorHeap* heap, uint32_t descriptorSize,
             Frame out[2], AcquireInfo* info = nullptr);

// The image in a slot Acquire returned (held until its next call), or null: shader-readable,
// for the gadget meshes' light (gadgetmesh::Draw).
ID3D12Resource* SlotTexture(int slot);
// The game's UI target from just after its UI pass (render/HudSplit.h) of the image in that slot,
// in COMMON (read by implicit promotion), or null when the image has no pair (hud.txt snapshot).
ID3D12Resource* SlotUiAfter(int slot);
// The game's main depth of the image in that slot (R32_TYPELESS, read as R32_FLOAT, in
// PIXEL_SHADER_RESOURCE), copied at the same present as its colour when native_stereo.txt asks for
// it (render/MainDepth.h, docs/NATIVE-STEREO.md); null if the slot's frame has none.
ID3D12Resource* SlotDepth(int slot);

struct Stats {
    uint64_t submitted = 0;
    uint64_t skipped = 0;
    uint64_t failed = 0;  // of the skipped: a slot's recording failed (CaptureRecovery.h)
    uint64_t shown = 0;     // Acquire calls that returned a new image
    uint64_t repeated = 0;  // Acquire calls that returned the held image again
    uint64_t shownImages = 0;  // distinct images shown (a new pair is 2, a mono image 1)
    // Why a call returned no new image (pairpick::Why), and calls that found none at all.
    uint64_t noNewImage = 0;
    uint64_t waitPartner = 0;
    uint64_t copyLate = 0;
    uint64_t nothing = 0;
};
Stats GetStats();

}  // namespace tsv::capture
