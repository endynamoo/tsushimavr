#pragma once

// The launcher's own rules: which settings there are, how their files are read and
// written, how the game is found through Steam, what each OpenXR runtime is called, and
// which of the game's graphics settings a profile writes, the preset cards, what the status
// checks mean and how each is fixed, and the text of a bug report. No Windows code here,
// so it can be tested on its own (launcher_selftest). docs/LAUNCHER-DESIGN.md has the plan.
//
// Every setting here is one of the mod's files in the game folder (docs/MOD-SETTINGS.md). The
// launcher only describes them: it never writes, removes or rewrites one (2026-12-10, the owner:
// "the launcher doesn't need to have any access to the mod settings"; LauncherMayWrite below).

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "core/ShippedDefaults.h"
#include "game/Blood.h"
#include "game/ModSave.h"
#include "game/NativeStereoFailure.h"
#include "game/ThumbSense.h"
#include "render/HeadsetResolution.h"
#include "render/Upscale.h"

namespace tsv::launcher {

// The project's name as players see it (2026-12-09; formerly TsushimaVR). Only the shown
// name: the files, folders, the exe and the release assets keep the TsushimaVR names, so
// that updates, installs and saves carry on.
inline constexpr const wchar_t* kProductName = L"Genkō: Fallen Tsushima";

enum class Tab { Sword, Combat, Hands, Body, Movement, Picture, Debug, Count };

inline const wchar_t* TabName(Tab tab) {
    switch (tab) {
        case Tab::Sword: return L"Sword";
        case Tab::Combat: return L"Combat";
        case Tab::Hands: return L"Hands";
        case Tab::Body: return L"Body";
        case Tab::Movement: return L"Movement";
        case Tab::Picture: return L"Picture";
        case Tab::Debug: return L"Debug";
        default: return L"";
    }
}

enum class Kind {
    On,       // the file turns it on
    Off,      // the file (no_...) turns it off
    Numbers,  // the file holds one or two numbers
    Choice,   // the file holds one of a few lines (Setting::choices); no file is the first
};

// One choice of a Choice setting: what the player sees, and the file's text (nullptr: no file).
struct Choice {
    const wchar_t* label;
    const char* text;
};

enum class Rule {
    None,
    Curve,   // the first number is 0, or 150 to 10000 either way (NativeDraw.h ValidCurve)
    Apart5,  // the second number is at least 5 more than the first
};

struct Setting {
    Tab tab;
    const wchar_t* file;
    Kind kind;
    const wchar_t* label;
    int count;  // of numbers
    float def[2];
    float low[2];
    float high[2];
    Rule rule;
    bool advanced;  // only shown with "Show advanced settings"
    bool tested;    // on in the tested settings for the alpha
    // An On file's text in the tested settings (--write-tested-settings, docs/MOD-SETTINGS.md).
    const char* content = nullptr;
    // Auto calibration writes its numbers (docs/AUTO-CALIBRATION.md).
    bool calibrated = false;
    // A Choice setting's choices, the first one with no file.
    const std::vector<Choice>* choices = nullptr;
};

// --- The save (docs/MOD-SAVE.md, game/ModSave.h) -------------------------------------------
//
// save.txt, on Home: the player's own setting, written as soon as it is changed (not by Save,
// Default or the presets). Carry (the default, also with no file): the game's saves in
// <game>\TsushimaVR Save\, the original ones copied in the first time; fresh: the same folder,
// empty the first time (a new game); original: the game's own folder in Documents.
inline constexpr const wchar_t* kSaveFile = modsave::kSaveFile;

inline const std::vector<Choice>& SaveChoices() {
    static const std::vector<Choice> all = {
        {modsave::ChoiceLabel(modsave::Choice::Carry), modsave::ChoiceText(modsave::Choice::Carry)},
        {modsave::ChoiceLabel(modsave::Choice::Fresh), modsave::ChoiceText(modsave::Choice::Fresh)},
        {modsave::ChoiceLabel(modsave::Choice::Original), modsave::ChoiceText(modsave::Choice::Original)},
    };
    return all;
}

// The choice save.txt holds (its index in SaveChoices()); no file is carry, as the mod reads it.
inline int SaveChoiceIndex(bool exists, const std::string& text) {
    return static_cast<int>(modsave::ChoiceOf(modsave::Parse(exists ? text : std::string())));
}

// The folder the game's saves are in for a choice (`game` and `documents` end in '\').
inline std::wstring SaveFolderFor(int choice, const std::wstring& game, const std::wstring& documentsGame) {
    return choice == static_cast<int>(modsave::Choice::Original) ? documentsGame
                                                                  : game + modsave::kFolderName + L"\\";
}

// --- Comfort (docs/COMFORT.md, src/xr/Comfort.h) ------------------------------------------
//
// Turning and the vignette are accessibility, not mod settings: players see them on the
// Comfort page, and the Movement tab has them too. Off by default: smooth turn and no
// vignette are how the mod played before.
inline const std::vector<Choice>& TurnChoices() {
    static const std::vector<Choice> all = {
        {L"Smooth", nullptr},
        {L"Snap 30°", "snap 30\n"},
        {L"Snap 45°", "snap 45\n"},
        {L"Snap 60°", "snap 60\n"},
        {L"Snap 90°", "snap 90\n"},
    };
    return all;
}

// foliage.txt (src/game/FoliageLayers.h, docs/FOLIAGE-LOD.md): no file is the layered, aligned
// defaults; a file with other words is kept as the player's own.
inline const std::vector<Choice>& FoliageChoices() {
    static const std::vector<Choice> all = {
        {L"Layered and aligned", nullptr},
        {L"Detailed grass only, as before 2026-12-07", "flowers 1\nalign off\ncentre off\nblend 0\n"},
        {L"The game's own distances", "off\n"},
    };
    return all;
}

// upscale.txt (render/Upscale.h, docs/UPSCALE.md): a sharper picture. Shipped `sharpen 0.6`
// (alternate eyes); with native stereo and the automatic VR anti-aliasing the launcher writes
// `fsr per_eye` (NativeUpscaleText, 2026-12-14). "The game's FSR" needs FSR (native AA or the upscaler) in the game's
// graphics; on a Radeon RX 9000 with AMD Software's FSR switch on, that FSR is FSR 4.
inline const std::vector<Choice>& UpscaleChoices() {
    static const std::vector<Choice> all = {
        {L"Off", nullptr},
        {L"Sharpen, light", "sharpen 0.3\n"},
        {L"Sharpen, medium", "sharpen 0.6\n"},
        {L"Sharpen, strong", "sharpen 1\n"},
        {L"The game's FSR (FSR 4 on a Radeon RX 9000), checked in the log, sharpened lightly", "fsr sharpen 0.3\n"},
        // XeSS and DLSS per eye (render/PerEyeUpscale.h, 2026-12-16): untested on Intel and NVIDIA cards.
        {L"\U0001F9EA The game's XeSS per eye under native stereo (Intel Arc; any card for a test), sharpened lightly",
         "xess per_eye sharpen 0.3\n"},
        {L"\U0001F9EA The game's DLSS per eye under native stereo (NVIDIA RTX), sharpened lightly",
         "dlss per_eye sharpen 0.3\n"},
        {L"The game's FSR per eye under native stereo (FSR 4 on a Radeon RX 9000), sharpened lightly: native stereo's default",
         "fsr per_eye sharpen 0.3\n"},
    };
    return all;
}

// vr_aa.txt (the Graphics page's VR upscaling pick since 2026-12-14; Mod, Picture): the game's anti-aliasing and upscaler in VR, over the
// launcher's automatic choice (ChooseVrAa below, docs/UPSCALE.md).
inline const std::vector<Choice>& VrAaChoices() {
    static const std::vector<Choice> all = {
        // The owner (2026-12-14): "recommend upscaling with FSR 4, as that's what is tested". FSR
        // is the recommended pick, the other vendors stay selectable, marked not per eye yet.
        // The order is VrAa's (VrAaIndex).
        {L"Automatic (recommended): per eye with native stereo, by the card: FSR 4 on a Radeon RX 9000, "
         L"\U0001F9EA DLSS on an RTX, \U0001F9EA XeSS on an Arc", nullptr},
        {L"SMAA, no upscaler", "smaa\n"},
        {L"FSR Quality upscaling (FSR 4, tested per eye): the most frame rate", "fsr\n"},
        {L"\U0001F9EA DLSS Quality per eye (NVIDIA RTX; untested)", "dlss\n"},
        {L"\U0001F9EA DLAA per eye, no upscaler (NVIDIA RTX; untested): automatic on an RTX card", "dlaa\n"},
        {L"\U0001F9EA XeSS Quality per eye (untested on Intel Arc)", "xess\n"},
        {L"FSR native AA, no upscaler (FSR 4, tested per eye)", "fsr_native\n"},
        {L"\U0001F9EA XeAA per eye, no upscaler (XeSS; untested on Intel Arc): automatic on an Arc card", "xess_native\n"},
    };
    return all;
}

// resolution.txt (render/HeadsetResolution.h, docs/HEADSET-RESOLUTION.md): EXPERIMENTAL. The
// game drawn in the shape of the headset's eye instead of the desktop's 16:9. Off by default;
// not headset-tested yet.
inline const std::vector<Choice>& ResolutionChoices() {
    static const std::vector<Choice> all = {
        {L"Off: the Resolution on the Graphics page", nullptr},
        {L"The headset's shape at the same cost (match)", "match\n"},
        // The owner (2026-12-09): "put me at 2880p": the runtime's own eye size, 2688 x 2880 on
        // his Quest; about 2.1x the pixels of 2560 x 1440.
        {L"The eye's own size (2880p on a Quest 3: 2688 x 2880, about 2.1x the cost)", "eye\n"},
        {L"The headset's shape, 50% of its pixels per side", "scale 50\n"},
        {L"The headset's shape, 60% per side", "scale 60\n"},
        {L"The headset's shape, 70% per side", "scale 70\n"},
        {L"The headset's shape, 85% per side", "scale 85\n"},
        {L"The headset's shape, 100% (very heavy)", "scale 100\n"},
    };
    return all;
}

inline const std::vector<Choice>& VignetteChoices() {
    static const std::vector<Choice> all = {
        {L"Off", nullptr},
        {L"Low", "low\n"},
        {L"Medium", "medium\n"},
        {L"High", "high\n"},
    };
    return all;
}

// haptics.txt (src/xr/Haptics.h, docs/HAPTICS.md): the combat haptics. On by default (no file);
// the menu's and the interactions' buzzes are the same in every choice, and telegraphs are
// never felt.
// weapon_physics.txt (game/WeaponPhysics.h): a dropped or thrown katana, tanto or scabbard as
// a rigid body. No file is on; the words tune it, `off` is the old drop.
inline const std::vector<Choice>& WeaponPhysicsChoices() {
    static const std::vector<Choice> all = {
        {L"On", nullptr},
        {L"Lively (bouncier)", "bounce 1.6\n"},
        {L"Without walls", "walls 0\n"},
        {L"Off (the old drop)", "off\n"},
    };
    return all;
}

// Getting on the horse by walking or jumping to it (auto_mount.txt: AutoInteract.h's horse kind,
// the owner 2026-12-08).
// map_scroll.txt (game/MapScroll.h): the scroll at the right hip that opens the game's map while
// the right grip holds it (or on the right forearm, the left grip), or the right thumb rest at the quiver. Off with no file. The same
// file's `focus_grip off` turns the focus grip off (game/FocusGrip.h; on with no file).
inline const std::vector<Choice>& MapScrollChoices() {
    static const std::vector<Choice> all = {
        {L"Off", nullptr},
        {L"Scroll on the right side", "hip\n"},
        {L"Scroll on the right forearm", "forearm\n"},
        {L"Thumb rest at the quiver", "quiver\n"},
    };
    return all;
}

// thumb_rest.txt (game/ThumbSense.h): whether the controllers have a thumb rest, the player's
// word only (2026-12-14: no Auto; the mod never switches by itself). Yes (no file) is the thumb
// rest; No is the thumb resting on the stick. The Controls page's Thumb rest pick writes it
// (PlayerPickFiles); a mismatch with what the controller reported shows ThumbRestWarning.
inline const std::vector<Choice>& ThumbRestChoices() {
    static const std::vector<Choice> all = {
        {L"Yes", nullptr},
        {L"No (thumb on the stick)", "no\n"},
    };
    return all;
}

// The Thumb rest pick that thumb_rest.txt holds, as the mod reads it (ThumbSense.h ParsePick):
// its index in ThumbRestChoices(); no file, `yes`, an old `auto` or any other word is Yes.
inline int ThumbRestIndex(bool exists, const std::string& text) {
    return static_cast<int>(thumbsense::ParsePick(exists, text));
}

// "Check Thumb Rest Settings" under Play: the Thumb rest pick (thumb_rest.txt) disagrees with
// what the controller reported on the last run (tsushimavr_state.txt thumb_rest_controller=,
// ThumbSense.h). Follows the pick as it is now, so changing it clears the warning at once.
inline constexpr const wchar_t* kThumbRestWarning = L"\u26A0 Check Thumb Rest Settings";
inline bool ThumbRestWarning(bool pickExists, const std::string& pickText, const std::string& stateText) {
    return thumbsense::CheckPick(thumbsense::ParsePick(pickExists, pickText),
                                 thumbsense::ControllerFromState(stateText)) != thumbsense::Mismatch::None;
}

// blood.txt (game/Blood.h): the Blood pick, three levels (2026-12-18, the owner: "Let's reduce the
// blood and offer a bloodless mode for streamers"; "This current blood mode will be max blood we
// will leave it as an option"). Normal (no file) is the reduced default, Max the blood up to
// 2026-12-17, None no blood anywhere. For the beta it sits under Play on the home screen (the
// owner: "Blood options should be under the play button for the beta and then we will move it to
// settings after"): Launcher.cpp BuildBloodPick is the one place that makes the control, so moving
// it is one call. Written only when the player changes it (PlayerPickFiles), keeping the file's
// other words (blood::WithMode); the mod reads it live (every 500 ms).
inline const std::vector<Choice>& BloodChoices() {
    static const std::vector<Choice> all = {
        {L"Normal", nullptr},
        {L"Max", "max\n"},
        {L"None", "none\n"},
    };
    return all;
}
inline constexpr const wchar_t* kBloodLabel = L"Blood";
inline constexpr const wchar_t* kBloodTip =
    L"Normal: some blood on hits and cuts (the default).\n"
    L"Max: the most blood, as before (two and a half times the game's own).\n"
    L"None: no blood anywhere, for streaming and recording. Hits, cuts and dismemberment still work.\n"
    L"Takes effect in the game within a second, even while you play.";

// The Blood pick blood.txt holds, as the mod reads it (Blood.h Parse): its index in BloodChoices()
// (the same order as blood::Mode); no file is Normal.
inline int BloodIndex(bool exists, const std::string& text) {
    switch (blood::ModeOf(exists, text)) {
        case blood::Mode::Max: return 1;
        case blood::Mode::None: return 2;
        default: return 0;
    }
}

// blood.txt's text for the pick `index` over the file as it is (`exists`, `text`): its other words
// kept. Empty: no file is needed (Normal and nothing else in it).
inline std::string BloodFileText(bool exists, const std::string& text, int index) {
    const blood::Mode m = index == 1 ? blood::Mode::Max : index == 2 ? blood::Mode::None : blood::Mode::Normal;
    return blood::WithMode(exists ? text : std::string(), m);
}

// controller.txt (game/SenseControls.h, docs/PSVR2.md): the controllers. Auto (no file) looks for
// PSVR2 in what the runtime says; Sense (PSVR2) turns the experimental Sense fixes on for them.
inline const std::vector<Choice>& ControllerChoices() {
    static const std::vector<Choice> all = {
        {L"Auto", nullptr},
        {L"Sense (PSVR2)", "sense\n"},
    };
    return all;
}

// handedness.txt (game/SenseControls.h): the hand that draws the katana from its scabbard. Auto
// (no file) is whichever hand grips the hilt, or Right on PSVR2 Sense controllers.
inline const std::vector<Choice>& HandednessChoices() {
    static const std::vector<Choice> all = {
        {L"Auto", nullptr},
        {L"Right", "right\n"},
        {L"Left", "left\n"},
    };
    return all;
}

inline const std::vector<Choice>& AutoMountChoices() {
    static const std::vector<Choice> all = {
        {L"On", nullptr},
        {L"Probe (logs only)", "probe\n"},
        {L"Off", "off\n"},
    };
    return all;
}

// native_stereo.txt (game/SyncStereo.h, docs/NATIVE-STEREO.md): both eyes rendered in each
// tick. Off with no file. When it cannot run, the game says why and closes (the owner,
// 2026-12-09: no silent fall-back), or with `on fallback` the eyes alternate for that run.
// game_hud.txt (xr/GameHud.h; the owner, 2026-12-11: "disable the UI ... build our own new UI
// on top"; 2026-12-16: "just leave the health and our banners and stuff"): which of the game's own
// HUD the headset shows. Menus, map, cutscenes and the mod's own banners are never touched; the
// flat window keeps the game's HUD. Health only (no file) is the default since 2026-12-16, not
// headset-tested yet. Its words top_band_down and top_right_in (xr/HudMoves.h, 2026-12-16) move the
// area's name and the pick-ups lower and further in, in the eyes, with any choice.
inline const std::vector<Choice>& GameHudChoices() {
    static const std::vector<Choice> all = {
        {L"Health only: the health bar, the heal/revive and standoff prompts and subtitles in front of you; no Resolve pips or stance corner; markers in the world", nullptr},
        {L"On: the game's whole HUD in front of you, as before", "on\n"},
        {L"Minimal: only subtitles, the heal/revive prompt, cards and the prompts in the world", "minimal\n"},
        {L"Off: none of the game's HUD (no subtitles, prompts or markers either)", "off\n"},
    };
    return all;
}

// hud_hide.txt (game/HudHide.h, docs/HUD-PERIPHERAL-CUES.md 3; the owner, 2026-12-16: "Remove the
// gadget selection and the weapon style selection from the UI so it doesn't pop up anymore ... Same
// with the hit indicator"): the game's own pop-ups and corner icons hidden at their source (the
// flat window too), and the mod's held RT and RB kept short so the wheels never open. Hidden with
// no file. Not headset-tested yet.
inline const std::vector<Choice>& HudHideChoices() {
    static const std::vector<Choice> all = {
        {L"Hidden: the stance and tool wheels, the stance symbol, the tool icons and the hit marker never pop up", nullptr},
        {L"Shown: the game's own pop-ups and corner icons, as before", "off\n"},
    };
    return all;
}

// hud_style.txt (game/HudStyle.h, docs/HUD-PERIPHERAL-CUES.md 2): the game's HUD options as its
// scripts see them, the save untouched. The game's own with no file. Not headset-tested yet.
inline const std::vector<Choice>& HudStyleChoices() {
    static const std::vector<Choice> all = {
        {L"The game's own HUD Style and arrow warnings (its Options)", nullptr},
        {L"No arrow warnings (the game's Projectile Indicator), for the mod's own edge cues", "arrow_indicator 0\n"},
        {L"Minimal: the game's Expert HUD (no detection meters, and no text on button prompts)", "minimal\n"},
    };
    return all;
}

// flat_ui.txt (xr/FlatUi.h; the owner, 2026-12-11: "We need that flat screen UI showing up in
// the XR view"): while the game waits for the player in play (a card, a tutorial's time stop, a
// confirm box, a choice), its flat image with its UI on the floating screen until dismissed.
// Auto with no file. Not headset-tested yet.
inline const std::vector<Choice>& FlatUiChoices() {
    static const std::vector<Choice> all = {
        {L"Auto: when the game waits for you (a card, a prompt, a confirm box, a choice)", nullptr},
        {L"Always: also whenever a card is on the game's HUD", "always\n"},
        {L"Never: your own eyes stay, the cards only on the HUD", "never\n"},
    };
    return all;
}

// The words both "On" picks write after the mode: the set the owner tested in the headset on
// 2026-12-14 ("looks good", "bake it in"; docs/NATIVE-STEREO.md "Defaults, 2026-12-14").
// history_cut=none is game/SyncStereo.h's default, written out to be seen. Not in it:
// shadow_probe (diagnostics only) and fog_composite (not headset-tested yet). 2026-12-15 (owner:
// "soft shadows looked better"): ss_shadows=0, the game's screen-space shadows off while pairs run.
#define TSV_NATIVE_STEREO_WORDS                                                                        \
    "own_streams=1\nown_light=1\nsky_query=1\neye_frustum=0\nocclusion_own=1\npresent_key=frame\n" \
    "pace=pair\nfog_history=1\nfog_rays=1\nown_proxy=1\nhistory_eyes=1\nlod_eye=right\nnoise_hold=1\n" \
    "occlusion_off=0\nhistory_cut=none\nfade_keep=1\ntile_left=0\nss_shadows=0\n"

// EXPERIMENTAL (the owner, 2026-12-12): a player's pick on the Graphics page (PlayerPickFiles),
// marked with the test tube (U+1F9EA), with kNativeStereoNote under it.
inline const std::vector<Choice>& NativeStereoChoices() {
    static const std::vector<Choice> all = {
        {L"Off", nullptr},
        {L"On (if it fails, the game says why and closes)", "on\n" TSV_NATIVE_STEREO_WORDS},
        {L"On, alternating eyes if it fails", "on fallback\n" TSV_NATIVE_STEREO_WORDS},
    };
    return all;
}

// The line under the Graphics page's native stereo pick. Since 2026-12-14 (the owner: FSR 4 per
// eye "looks great") the automatic VR anti-aliasing with native stereo is the game's FSR native
// AA with each eye its own FSR history (ChooseVrAa, NativeUpscaleText); SMAA (or SMAA T2x) stays
// a pick on the Picture page. DLSS and XeSS are coming.
// The Graphics page's main control and its words (the owner, 2026-12-14: "describe the Headset
// and Scale as the main graphics slider, and recommend upscaling with FSR 4").
inline constexpr const wchar_t* kHeadsetScaleIntro =
    L"Headset and Scale set how many pixels each eye renders: the biggest effect on sharpness and frame rate. "
    L"Start at your headset's preset, 100%; lower it for more frame rate, raise it for sharpness.";
inline constexpr const wchar_t* kUpscaleRecommendation =
    L"Recommended: FSR 4 (tested). With native stereo, each eye gets its own FSR history. FSR Quality upscaling "
    L"gives the most frame rate. DLSS and XeSS per eye: \U0001F9EA untested, Automatic on an NVIDIA RTX or Intel Arc card.";
// game-fg (2026-12-14, the owner: "I should be setting the game's frame gen on, and it should
// work"): the VR profile's Frame gen box is the GAME'S own Frame Generation (its FrameGen setting),
// which the mod runs per eye in VR (game_fg.txt, render/GameFrameGen.h). It is written for VR only
// where the mod can route it per eye (native stereo and an FSR VR upscaling pick, FsrFrameGenAvailable);
// DLSS frame generation stays off in VR (not routed per eye yet). The mod's own FSR path
// (fsr_framegen.txt) is a file on the Picture page, off by default.
inline constexpr const wchar_t* kFrameGenVrLabel = L"\U0001F9EA Frame generation (the game's, per eye)";
inline constexpr const wchar_t* kFrameGenFlatLabel = L"Frame gen";
inline constexpr const wchar_t* kFrameGenVrTip =
    L"Experimental: the game's own frame generation (as in its Graphics menu), run by the mod for each eye on its "
    L"own: a made frame between each eye's own images, shown in the headset. Needs native stereo and an FSR VR "
    L"upscaling pick (Automatic, FSR Quality or FSR native AA). The headset's rate is never lowered. DLSS frame "
    L"generation stays off in VR.";

inline constexpr const wchar_t* kNativeStereoLabel = L"\U0001F9EA Native stereo";
inline constexpr const wchar_t* kNativeStereoNote =
    L"Experimental. FSR per eye is its default anti-aliasing (FSR 4 on a Radeon RX 9000); SMAA stays selectable. DLSS, XeSS: coming.";

// The native stereo pick that native_stereo.txt holds: its index in NativeStereoChoices(). No
// file, or a file that does not ask for `on`, is Off; `on` with `fallback` after it, the third.
inline int NativeStereoIndex(bool exists, const std::string& text);

// What the launcher says about native_stereo_failed.txt (game/NativeStereoFailure.h): the box
// it shows once (`show`: there and not seen yet), and its line on the System page.
inline std::wstring WideAscii(const std::string& text) {
    std::wstring out;
    for (const char c : text) out += static_cast<wchar_t>(static_cast<unsigned char>(c));
    return out;
}

inline bool ShowStereoFailure(const syncstereo::Failure& f) {
    return f.there && !f.seen && !f.reason.empty();
}

inline std::wstring StereoFailureBox(const syncstereo::Failure& f) {
    return L"Native stereo failed at the last start" + (f.when.empty() ? L"" : L" (" + WideAscii(f.when) + L")") +
           L":\n\n" + WideAscii(f.reason) + L"\n\n" +
           (f.fallback ? L"The game went on with the eyes alternating (Native stereo: On, alternating eyes if it fails)."
                       : L"The game was closed, so that you would not play without it.") +
           L"\n\nTo turn Native stereo off, pick Off at Settings, Graphics, Native stereo (or delete "
           L"native_stereo.txt in the game folder). Open the game folder now?";
}

inline std::wstring StereoFailureLine(const syncstereo::Failure& f) {
    if (!f.there || f.reason.empty()) return L"No failure on record";
    return (f.when.empty() ? std::wstring() : WideAscii(f.when) + L": ") + WideAscii(f.reason) +
           (f.fallback ? L" (went on in alternating eyes)" : L" (the game closed)");
}

// arm_sprint.txt (game/ArmSprint.h, docs/ARM-SWING-SPRINT.md): running arms move Jin, up to
// 3x his run (2.5x at firm swings; past the threshold, the arms' speed sets his). On by default
// (the owner's rule); headset-tested at 1.25x (2026-12-09), the 2026-12-10 boost not yet.
inline const std::vector<Choice>& ArmSprintChoices() {
    static const std::vector<Choice> all = {
        {L"On: swing your arms to run, harder to sprint (the stick's way if pushed, else ahead)", nullptr},
        {L"Only with the stick pushed (the arms add speed)", "direction stick\n"},
        {L"Probe (logs only)", "probe\n"},
        {L"Off", "off\n"},
    };
    return all;
}

// back_slot.txt (game/BackSlot.h): no file is on.
inline const std::vector<Choice>& BackSlotChoices() {
    static const std::vector<Choice> all = {
        {L"On", nullptr},
        {L"Off", "off\n"},
    };
    return all;
}

inline const std::vector<Choice>& HapticsChoices() {
    static const std::vector<Choice> all = {
        {L"On", nullptr},
        {L"Gentle", "contact 0.5\nimpact 0.7\ndamage 0.7\n"},
        {L"Strong", "contact 1.5\nimpact 1.5\ndamage 1.5\n"},
        {L"Off", "off\n"},
    };
    return all;
}

// --- Debug switches ----------------------------------------------------------------------

// The mod's diagnostics: each one only logs (or records to a file next to the log), and none
// changes how the game plays. They are never in the tested settings, and all are off by
// default. docs/DEBUG-TOOLS.md says which to use for a bout, and how to read what they write.
// Fallback is the exception: a way back to old code that may have to ship (camera_legacy.txt,
// the camera before the eye anchor: docs/EYE-ANCHOR.md). Off by default, like the rest.
enum class DebugGroup { Combat, Enemies, Body, Markers, Rendering, Fallback, Count };

inline const wchar_t* DebugGroupName(DebugGroup group) {
    switch (group) {
        case DebugGroup::Combat: return L"Combat";
        case DebugGroup::Enemies: return L"Enemy AI and directors";
        case DebugGroup::Body: return L"Body, hand-overs and IK";
        case DebugGroup::Markers: return L"Input and markers";
        case DebugGroup::Rendering: return L"Rendering, audio and crashes";
        case DebugGroup::Fallback: return L"Fallbacks to old code (these change how it plays)";
        default: return L"";
    }
}

struct DebugSwitch {
    const wchar_t* file;
    DebugGroup group;
    const wchar_t* what;  // what it logs, in one line
};

// In the order of the Debug tab. Development switches that change how the game plays (the
// camera_*, proj_*, react_* files, pose_latency.txt ...) are not diagnostics: they are in
// DevSwitches(), and only in docs/DEBUG-TOOLS.md.
inline const std::vector<DebugSwitch>& DebugSwitches() {
    static const std::vector<DebugSwitch> all = {
        // Combat
        {L"hit_log.txt", DebugGroup::Combat, L"Every hit that reaches a person or Jin: its flags and amounts (snapshots in hit_snaps.bin)"},
        {L"melee_tags.txt", DebugGroup::Combat, L"The reaction tags of the game's melee hits, the last foe's tags, and where each holds the other"},
        {L"pair_trace.txt", DebugGroup::Combat, L"How an enemy's move makes its target guard: move states, plans and pair rows"},
        {L"plan_probe.txt", DebugGroup::Combat, L"Every plan the game weighs for Jin (X, Y, abilities) with its rows: thousands of lines"},
        {L"combat_trace.txt", DebugGroup::Combat, L"The combat arbiter's decisions, swing by swing (CombatArbiter)"},
        {L"record_states.txt", DebugGroup::Combat, L"Jin and his last foe 20 times a second to state_snaps.bin; block points and moves in the log"},
        {L"gadget_probe.txt", DebugGroup::Combat, L"Jin's quick-fire tool, his ammo counts, and every ammo launched near him"},
        {L"death_probe.txt", DebugGroup::Combat, L"Enemies dying near Jin: the killing hit, life states, pose jobs and key joints (death_trace.csv), the dropped weapon's fall"},
        {L"corpse_probe.txt", DebugGroup::Combat, L"Dead enemies: what the game reads to decide when to take them away, and what took each one (docs/CORPSE-LIFETIME.md)"},
        {L"enemy_weapons.txt", DebugGroup::Combat, L"Dead enemies' weapons: type, box, place, the game's grip, drop group, how long they lie; with pull, what the force pull would take; with take, grip or force pull a dead swordsman's sword or a spearman's pole to fight with it (both hands steer a pole or a two-handed sword; nopoles: swords only; grip forward|reverse|auto: the grip a taken weapon comes in, forward by default); a taken shield guards, makes an attacker recoil when swung into his strike, and bashes with its face: a bump from shield_bash_hit 150 cm/s, sent flying from shield_bash_launch 200, the body's own run counted shield_bash_run 1 times (shield_bash_force 1, shield_bash_damage 0.1 of the katana's hit; noshield_bash: it guards only); its face toward an enemy's bash or kick blocks it, the player shoved back shield_brace_push 40 cm (noshield_brace: no brace)"},
        {L"standoff_probe.txt", DebugGroup::Combat, L"Standoff states, and Y and D-pad up as they go up (read when the game starts)"},
        // Enemy AI and directors
        {L"wave_trace.txt", DebugGroup::Enemies, L"The enemy directors' waves twice a second: each member's role and order (attack, wait, shoot)"},
        {L"enemy_census.txt", DebugGroup::Enemies, L"Every second: the enemies near Jin, their class, health, guard points, move and pair state, distance"},
        {L"enemy_scan.txt", DebugGroup::Enemies, L"One search of memory for characters near the view (used up; results in enemy_scan_<tick>.txt)"},
        // Body, hand-overs and IK
        {L"headwear_probe.txt", DebugGroup::Body, L"Jin's draws every 2 s: each part's key (face, hair, mask, helmet or other), its passes (the main view, shadows), what was hidden, and the views he is drawn in (docs/HEADWEAR.md)"},
        {L"tanto_probe.txt", DebugGroup::Body, L"Jin's carried things every 2 s: type, joint, place and box, to confirm which is the tanto"},
        {L"movement_probe.txt", DebugGroup::Body, L"One line per move of Jin's through the game's move solve to movement_probe_<date>.csv: who moved him, the time step, root motion, velocity, controller mode"},
        {L"jin_states.txt", DebugGroup::Body, L"Jin's move, pair, partner, action, health and horse as they change: who has his body"},
        {L"pose_trace.txt", DebugGroup::Body, L"20 s of camera updates and presents to pose_trace.bin: the pose's latency (used up)"},
        {L"rig_scan.txt", DebugGroup::Body, L"Searches once a second for camera and rig objects near the head"},
        {L"bone_parent_probe.txt", DebugGroup::Body, L"The bone parents of each new pose job"},
        // Input and markers
        {L"sync_marks.txt", DebugGroup::Markers, L"A 'mark: N' line every second, and one when a switch file comes or goes, to line a video up with the log"},
        {L"miss_mark.txt", DebugGroup::Markers, L"L3 after a swing that should have hit: the last 1.5 s of the blade, the nearest enemy, and why no hit"},
        {L"input_probe.txt", DebugGroup::Markers, L"The game's pad object: its bits per frame, the moves' presses, the sticks, the devices and main pad, the virtual pad's lag in frames, and who reads input directly (read at start)"},
        // Rendering, audio and crashes
        {L"draw_trace.txt", DebugGroup::Rendering, L"The draw calls of a few frames to draw_trace_<n>.log, when the file is saved again in the game (read at start)"},
        {L"slice.txt", DebugGroup::Rendering, L"Mesh slicing (read at start; off without the file). `kill` (as shipped): an enemy killed by a blade is cut where each stroke goes through the body, until the game removes it; `kill off` and on again while the game runs; words after it: `bodies <1-4>` (how many take cuts at once; up to eight lie in pieces), `thrown <0-1>` (the share of the death's throw kept when the killing stroke cuts), `blood off`, `speed <m/s>` a stroke needs, and the rest of BodyPieces.h's tuning. The other words are for research. No word: a read-only probe of one enemy's draws, root signatures, vertex shader outputs and shadow matrices, in the log. `on`: also judges every kill (Mushin, or a hard two-handed swing across the torso) and builds his pipelines' cut variants as a link test; `fixed`: any kill, a level cut at his chest. `visual on` draws the cut (the lower part only); off by default. `halves [n]` (none of the above): the next enemy a blade kills is drawn as n pieces, 30 cm apart (`apart`, `height`, `cap off`)"},
        {L"hud_trace.txt", DebugGroup::Rendering, L"L3 writes the HUD split's passes from 3 s before to 5 s after the press to hud_trace_<n>.log (read at start)"},
        {L"crash_dump.txt", DebugGroup::Rendering, L"How much the crash handler's minidump holds: small, indirect (no file: the memory near every stack and register pointer) or full; to D:\\TsushimaVR-recordings\\crash_dumps when that folder is there (the last 10)"},
        {L"dred.txt", DebugGroup::Rendering, L"D3D12's breadcrumbs (DRED), to name the GPU's last commands in a GPU crash"},
        {L"debug_overlay.txt", DebugGroup::Rendering, L"The body's debug lines over the view in the headset"},
        {L"debug_panel.txt", DebugGroup::Rendering, L"A see-through panel lower left in the headset: the stereo (native pairs, alternating eyes, mono), frame generation, upscaling, the frame rates and a graph of frame times; words: on, off, hidden, left, right, low, high, alpha <0..1>, scale <x>, distance <m>; both stick clicks together (within 50 ms) show or hide it (xr/DebugPanelLayer.h)"},
        {L"fps_cap.txt", DebugGroup::Rendering, L"The game's frame-rate cap while the headset runs: on without the file, at the headset's rate (twice it with alternating eyes, 144 for 72 Hz); words: on, off, rate auto or <N> presents a second, backoff on|off (off by default: lowering the frame rate in the headset makes people sick, xr/FpsCap.h)"},
        {L"controller_profiles.txt", DebugGroup::Markers, L"OpenXR bindings for every controller the runtime supports (Index, Vive, WMR, HP Reverb G2, Pico 4, simple, Steam Frame), Touch first; the word touch suggests Touch only; `xr controllers:` names the active one (xr/ControllerBindings.h, docs/STEAM-FRAME.md)"},
        {L"headset_rate.txt", DebugGroup::Rendering, L"The headset's refresh rate asked of the runtime (XR_FB_display_refresh_rate), never one below its own: empty asks for the rate its frame period names when its refresh is below it; words: max, keep, or a rate in Hz; an `xr refresh: 10 s:` line names what holds the loop (xr/RefreshRate.h)"},
        {L"audio_probe.txt", DebugGroup::Rendering, L"The game's audio listener and the sounds around it, once a second (read when the game starts)"},
        {L"sound_probe.txt", DebugGroup::Rendering, L"The game's Wwise events, RTPCs and states around each slow motion (a perfect parry): the IDs for mushin_sound.txt and sound_block.txt, and each event the first time it plays (read when the game starts)"},
        {L"combat_fx_probe.txt", DebugGroup::Rendering, L"The picture around each fight's start and each L3, 1.5 s before to 2.5 s after, to combat_fx_probe_<n>.log: time scale, fight flag, census, fader, and the floats it finds rising with the fight (it looks through memory: a short bout only)"},
        // Fallbacks to old code
        {L"camera_legacy.txt", DebugGroup::Fallback, L"The old camera: the view placed as before the eye anchor (no crouch follow, the whole head hidden)"},
    };
    return all;
}

inline const DebugSwitch* FindDebug(const wchar_t* file) {
    for (const DebugSwitch& d : DebugSwitches()) {
        if (std::wcscmp(d.file, file) == 0) return &d;
    }
    return nullptr;
}

// A preset sets the whole Debug tab: its files on, every other debug file off.
struct DebugPreset {
    const wchar_t* name;
    const wchar_t* what;
    std::vector<const wchar_t*> files;
};

// sync_marks.txt is in each, so that the video of the bout lines up with its log.
inline const std::vector<DebugPreset>& DebugPresets() {
    static const std::vector<DebugPreset> all = {
        {L"Combat bout", L"Hits and misses, the enemies' guards and plans, the directors' waves",
         {L"hit_log.txt", L"melee_tags.txt", L"pair_trace.txt", L"plan_probe.txt", L"wave_trace.txt",
          L"combat_trace.txt", L"miss_mark.txt", L"enemy_census.txt", L"sync_marks.txt"}},
        {L"AI bout", L"What the enemies are told and do: waves, plans, pairs, who is near",
         {L"wave_trace.txt", L"pair_trace.txt", L"plan_probe.txt", L"enemy_census.txt", L"sync_marks.txt"}},
        // Not pose_latency.txt: it is a delay (frames) to try, not a log, and empty it is 0.
        // pose_trace.txt is the measurement of the pose's latency.
        {L"Body bout", L"Who has Jin's body, his states, and the pose's latency",
         {L"record_states.txt", L"combat_trace.txt", L"jin_states.txt", L"pose_trace.txt", L"sync_marks.txt"}},
        {L"All debug off", L"No diagnostics, as a player has it", {}},
    };
    return all;
}

inline bool PresetHas(const DebugPreset& preset, const wchar_t* file) {
    for (const wchar_t* f : preset.files) {
        if (std::wcscmp(f, file) == 0) return true;
    }
    return false;
}

// Switch files the mod reads that are neither settings nor diagnostics: experiments and
// development knobs, which change how the game plays (docs/DEBUG-TOOLS.md lists them). The
// launcher never writes them; launcher_selftest checks that every switch the mod reads is
// in one of the three lists.
inline const std::vector<const wchar_t*>& DevSwitches() {
    static const std::vector<const wchar_t*> all = {
        L"aim_target.txt", L"auto_center.txt", L"body_test.txt", L"body_yaw.txt",
        L"bow_grips.txt", L"camera_pitch.txt",
        L"bow_nock.txt",  // the nock at the string (BowNock.h); on without it
        L"heap_net.txt",  // `watch 0`: the small-block heap's tripwire off (HeapWatch.h); on without it
        L"perf_meter.txt",  // perf/game-thread: the word `off` stops the perf meter (PerfMeter.h) and the frame-time meter; `lists` times the game's command lists (FrameTimeMeter.h); measures without it
        L"eye_redraw.txt",  // `always`: the headset's eyes drawn every headset frame, as before 2026-12-28; without it only when their picture changed (xr/EyeRedraw.h)
        L"xr_preview.txt",  // both eyes read back every 45 drawn frames into %TEMP%\\tsushimavr\\xr_preview.bmp, a developer's view (read at start)
        L"grab_prefer.txt",  // the grabs' weights: nearness, the palm's way (GrabChoice.h)
        L"grab_system.txt",  // the grab system's selection and weights (Grab.h); its shadow runs without it
        L"hand_interact.txt",  // the game's interacts by hand: grab loot, push doors, pray, touch, a hand in the water (HandInteract.h); probe logs them
        L"walkup.txt",  // walk-up interactions: the bamboo strike by one real cut, the prompts' text-id table (the game's Collect prompts taken by walking up; nocollect), the probe; bamboo repeat (dev) (Walkup.h)
        L"auto_traverse.txt",  // walking into a squeeze-through (or a crawl) takes it, on without it; off, probe (logs only), setstate, hide (AutoTraverse.h)
        L"auto_interact.txt",  // the interaction system's rules per kind: horse, squeeze, crawl, door, loot, talk, activity, prompt; walking in and the right trigger (Interaction.h, docs/INTERACTION.md)
        L"scabbard.txt",  // a held scabbard as a weapon, on without it (Scabbard.h)
        L"dual_wield.txt",  // either blade in either hand, either way, on without it (DualWield.h)
        L"ridge_draw.txt",  // the katana kept in the hand and drawn on a roof's ridge, the game's no-weapon key; answer, hold, any_refusal, probe (RidgeDraw.h)
        L"no_throw_release.txt",  // the old release speed (40 ms filters) and catch glides (ThrowRelease.h)
        L"no_weapon_grip.txt",  // the old grip at a take: each hand's own grip when across or pulled (Weapon.h)
        L"no_two_hand.txt",  // only the katana's left hand as its second, as before (TwoHand.h)
        L"second_grip.txt",  // when a second hand on a two-handed grip lets go: live words, `old` the rule before 2026-12-18 (SecondGrip.h); the shipped numbers without it
        L"no_katana.txt",  // the mod as if Jin owns no katana (and no tanto unless `tanto`): fists and enemy weapons (JinArms.h, docs/NO-KATANA.md)
        L"no_sheathe_guard.txt",  // a block or a parry may sheathe the tanto, as before (SheatheGuard.h)
        L"no_weapon_pull.txt",  // the old per-weapon force pulls, not the weapon system's (ForcePull.h)
        L"no_weapon_collide.txt",  // held weapons pass through each other; only the first stops at Jin and the world (WeaponCollide.h); no collision layer (CollisionLayer.h)
        L"weapon_finder.txt",  // the dropped-weapon finder: markers and the highlight, on without it; off, size, reach_only, dim (WeaponFinder.h)
        L"hand_to_hand.txt",  // the bare hands: fists punch, forearms block and parry; off without it (Unarmed.h)
        L"parry_kick.txt",    // a perfect arm parry, then a swing, kicks him; `probe` logs only (ParryKick.h)
        L"hand_signs.txt",  // the seal stance and its spells (HandSigns.h): spell <id> [as <effect>] <signs>, step; off without it
        L"jutsu.txt",  // the hand-sign spells' costs and cooldowns (Jutsu.h): cost <spell> <Resolve>, cooldown <spell> <s>, key hachiman <hex>, off; the defaults without it
        L"spirit_creator.txt",  // "Create your samurai" at the spirit start (SpiritCreator.h, docs/SPIRIT-CREATOR.md): the Samurai page opened once the spirit start is done, Rise to play; delay <ms>, wake hold|free, test (once on any save); nothing without it
        L"classes.txt",  // the onryō's paths (Classes.h, docs/CLASSES.md): the Samurai page's Class row, a class per jutsu school (its arts' Ki x cost, power x power, a passive, its look and voice); cost, power, other, passive on|off, look on|off; nothing without it
        L"ki_levels.txt",  // Ki levels (KiLevel.h, docs/KI-LEVELS.md): on (the onryō's and the enemies' levels, the delta's damage, Ki sense on the focused hearing), scale off, sense focus|always|off, the bands and scales; nothing without it
        L"reinforce.txt",  // heat and the relief director (Reinforce.h, docs/MACRO-LOOP.md 3): no alarm, no relief; waves by heat, fort and party from held places near, added out of view, or far out; Unseen, Swift and Unbroken when a place falls; probe, delay, gap, per_wave, most, heat <input> <v>; nothing without it
        L"followers_probe.txt",  // the follower probe (FollowerProbe.h, docs/MACRO-PROBES.md): `probe` once each time it comes in: a friendly person of the game's own copied, stood still for a minute, then beside you; japanese, camp, ronin, noseed; nothing without it
        L"economy.txt",  // the economy (EconomyPlay.h, docs/MACRO-LOOP.md 5): freed villages make craft items while you play, Collect on the War page, a raid held and a camp's fall pay at once, into the smith's materials; the villages' people need food, water, shelter and supplies (docs/MORALE.md; no_morale); off; nothing without it
        L"dialogue.txt",  // talking to the people of a freed village (DialoguePlay.h, docs/DIALOGUE.md): the headman, recruiter, smith and trader, walked up to and spoken to with the right trigger; reach, centre, facing, stop <x>, no_news; off; nothing without it
        L"villages.txt",  // the village table (Villages.h, docs/VILLAGES.md): each village's trade, region, roles, cap, on/off, and vendor lines (a role at a spot); the player's file, written once by the mod (header only until the owner picks), the built-in defaults for any village without a line
        L"ki.txt",  // Ki, the mod's abilities' keys (Ki.h): off (back to Resolve), free, gadgets ki|ammo, most, start, floor, regen, koiguchi_regen <x> (in combat, the hilt pushed up: Ki fills x this the regen), cost <ability> <keys>, gain <source> <Ki>; on without it
        L"ghost_host.txt",  // Bunshin, the shadow double (jutsu/ShadowDouble.h): off, echoes <n>, seconds <s>, reach <m>, strikes <x>, rank <1..3>
        L"damage_power.txt",  // real hits by the game's MeleeDamage, on without it (DamagePower.h)
        L"damage.txt",  // hits to kill: a strike does at least most health / N by class, on without it; hits off, hits <class> <n>, bonus, difficulty (HitsToKill.h)
        L"dismember.txt",  // killing cuts take a head or limb off, on without it (Dismember.h)
        L"death_anims.txt",  // killing hits with the blade's real speed and tag, on without it (DeathProbe.h)
        L"ragdoll.txt",  // the ragdoll on enemies' deaths: probe (logs) or on (writes); off without it (RagdollGame.h)
        L"corpse_hits.txt",  // a blade, fist or foot on a corpse: the game's flesh sound, a push, blood, a pulse; nothing without it (CorpseHit.h)
        L"no_glints.txt",  // the red and blue glints refused at the source, on without it; off shows them (NoGlints.h)
        L"attack_tell.txt",  // a buzz for an attack at Jin (two: red, one: blue), on without it; off, red/blue <effect> (NoGlints.h)
        L"gash.txt",  // blood spots along a blade's cut, on without it (Gash.h)
        L"headwear.txt",  // parts of his head out of the view only, by hand (Headwear.h)
        // His whole head out of the main view only, his shadow keeping it; on without it (on,
        // off, probe, radius <cm>; Headwear.h HeadView, docs/HEAD-SHADOW-PLAN.md 6).
        L"head_view.txt",
        L"camera_reset.txt", L"camera_target.txt", L"camera_yaw.txt",
        L"cutscene_hold.txt", L"dxbc_shaders.txt", L"finisher_old_feel.txt",
        L"enemy_defend.txt",  // real hits count toward enemies defending, on without it (EnemyDefend.h)
        L"enemy_block_anim.txt",  // a guarded swing plays his own block, on without it (EnemyReaction.h)
        L"kage_kill_anim.txt",  // Kage-Kubi's cut plays his own Kill reaction, off without it
        L"no_driver_stack_fix.txt",
        L"no_fast_exit.txt",  // the process ends at ExitProcess, on without it (ExitGuard.h)
        L"xr_game_queue.txt",  // the headset draws on the game's queue, its own without it
        L"no_steady_render.txt",  // steady render off, over steady_render.txt (SteadyRender.h)
        L"keep_tutorial_freeze.txt",  // the tutorials' time stops kept (CutsceneSkipGame.cpp)
        // A prompt's time stop in play (a new item's card): A pressed for its confirm, then taken
        // off the game's list if it stands; on with no file: confirm, release, probe, off
        // (PromptStop.h, docs/ITEMS-AND-INVENTORY.md).
        L"prompt_stop.txt",
        // The game's tutorial pop-ups (its trainers): off with no file, asked complete before
        // they show; `on` the game's own, `probe` logs (Tutorials.h).
        L"tutorials.txt",
        // The flat game's progression cards (new tool, new item, the techniques screen a level-up
        // puts up): off with no file, confirmed and closed for the player; `on` the game's own,
        // `probe` logs (Progression.h). `off` also stops the experience (ProgressionXp.h); `xp`,
        // `noxp` and `xpprobe` set that alone.
        L"progression.txt",
        // A new item without a stop (ItemBanner.h): its time stop and card go at once with no A,
        // a banner at the lower left says what came; the mod ships it on, off with no file.
        // Words: on, off, seconds <s>, yaw <deg>, pitch <deg>.
        L"item_banner.txt",
        // The game's own item grants (ItemGrants.h): `grants block` (the default, also with no
        // file) keeps the story's helmets, masks, charms, armour and horse gear out of the
        // inventory; `blockall` every gear kind; `allow` the game's own; `probe` logs only.
        // `notices stamp` (the default) keeps the game's item, unlock and tutorial notices off the
        // HUD at their source; `notices keep|probe`, `stamp <kind>`, `show <kind>`.
        L"items.txt",
        L"first_person.txt", L"first_person_cameras.txt", L"focus_game.txt", L"guard_break.txt",
        L"guard_react.txt", L"guard_window_block.txt", L"hand_mount.txt", L"hand_mount_capture.txt",
        L"hit_kind.txt", L"hit_tag.txt", L"horse_call.txt", L"horse_gaze_steer.txt",
        L"legacy_camera_hooks.txt", L"neck_offset.txt", L"no_horse_hold.txt", L"no_horse_straight.txt",
        L"no_horse_turn.txt", L"no_move_view.txt", L"no_pair_hold.txt", L"no_square.txt",
        L"no_thatch_hide.txt", L"pair_react.txt", L"parry_swing.txt", L"parry_timing.txt",
        L"pole_parry.txt",  // a pole's thrust parried: across its line, a flick (PoleParry.h)
        L"dodge_counter.txt",  // after a perfect dodge, a swing asks the dash strike (DodgeCounter.h); dodge_window
        L"tanto_impale.txt",  // after a tanto perfect parry, a swing asks the dive; probe: log only (TantoImpale.h)
        L"pose_latency.txt", L"pose_test.txt", L"proj_slice1.txt", L"proj_test.txt",
        L"proxy_arms_rest.txt", L"proxy_body.txt", L"proxy_render.txt", L"react_browse.txt",
        L"bow_bend.txt", L"calibrate_now.txt", L"calibrated_this_start.txt", L"handover_early.txt", L"handover_late.txt", L"rein_bisect.txt",
        L"rein_attach_probe.txt",  // what holds the rein's hand end (ReinAttachProbe.h)
        L"rein_rope_probe.txt",  // the rein's own 13-joint skeleton, and its lift test (ReinRopeProbe.h)
        L"blade_layers.txt",  // what the drawn katana stops at, and its probe (docs/BLADE-TREES.md)
        L"prayer_pose.txt",  // the VR menu's prayer pose: where the hands go (PrayerPose.h)
        L"eye_tag.txt",
        L"xr_capture.txt",  // the headset's view to a pipe for recordings (xr/XrCapture.h, docs/XR-CAPTURE.md)
        L"no_hud_tint_guard.txt",  // the low-health vignette kept off the HUD, on without it (HudTint.h)
        L"controller_overlay.txt",  // the Touch controllers in the window, for recordings
        L"launcher_dev.txt",
        L"cutscene_pov.txt",  // POV cutscenes: limits and camera lists (docs/CUTSCENE-POV.md)
        // The held-A cutscene skip: on with no file, "off" or its numbers (docs/CUTSCENE-SKIP.md);
        // and the mark the mod leaves while a skip has the game's sound off.
        L"cutscene_skip.txt", L"cutscene_skip_muted.txt",
        L"flat_ff.txt",  // flat mode: the cutscene fast-forward alone, auto|hold|off (FlatFastForward.h)
        L"skip_seek.txt",  // the cutscene timeline probe (SkipSeekProbe.h)
        L"skip_probe.txt",  // the game's own skip, caught in the log (SkipProbe.h)
        // the title menu cut down: Start, Load, Quit, Options small (docs/MAIN-MENU.md); and `vr on|off`,
        // the VR main menu in the boot's realm (on with no line; docs/VR-MAIN-MENU.md)
        L"main_menu.txt",
        // The menu button in play: `vr` (the mod's VR menu, never START) or `game` (the game's
        // START); `pause on|off`, `screen on|off` (docs/VR-MAIN-MENU.md 4.6, InGameMenu.h).
        L"menu_button.txt",
        L"auto_continue.txt",  // the title's Continue confirmed once a launch: straight to Jin (MAIN-MENU.md)
        // The seamless boot: black from the calibration to Jin, then a fade (off with no file in S1;
        // "off", fade, settle, limit, delay, early, start; captures/SEAMLESS-BOOT-RESEARCH-2026-12-07.md
        // and captures/SEAMLESS-FAST-2026-12-08.md).
        L"seamless_boot.txt",
        // Straight to the title menu, the boot movie (Sony, PlayStation Studios, Sucker Punch,
        // Nixxes) never made: on with no file, "off" in it plays it (docs/MAIN-MENU.md).
        L"skip_splash.txt",
        // Kage-Kubi, the tanto's blink and cut: on with no file, "off" or its numbers (range,
        // cooldown, cost, fade, the smoke's) in it (docs/KAGE-KUBI.md).
        L"kage_kubi.txt",
        // The Iai Flash, a quick draw from the scabbard cuts the enemy looked at: on with no file,
        // "off" or its words (speed, draw_time, cone, far_cone, ready_tick, miss_pulse, across,
        // reach, dash, dash_reach, dash_cone, cooldown, cost, strike, key, kill, fallback, damage,
        // probe) in it (docs/IAI-FLASH.md).
        L"iai.txt",
        // Chi-Homura, the blade's life-stealing fire: on with no file, "off", its numbers, the
        // effects' IDs, `probe`, `list` and `cycle` in it (docs/CHI-HOMURA.md).
        L"chi_homura.txt",
        // Grass touch: the player's body, arms and blades push the grass, flowers and bushes aside
        // through the game's displacement map: on with no file, "off", `probe`, `test`,
        // `body <cm>`, `hands <cm>`, `blade <cm>`, `strength <x>`, `low <cm>` in it
        // (docs/GRASS-TOUCH.md).
        L"grass_touch.txt",
        // The VR controllers go into the game's own pad object, no virtual gamepad and no driver
        // (the default from 2026-12-15): `vigem` (or `vigem on`) asks for the legacy virtual pad
        // through ViGEmBus instead, `vigem off` or no word keeps the game's own pad; `direct` (the
        // old word, now the default anyway), `ignore_blocked`, `raw_sticks` (xr/PadInject.h, xr/InputPath.h,
        // docs/OPENXR-ONLY.md "Re-audit 2026-12-15"); and the moves
        // asked of the game by key, on with no word: `horse_call_direct`, `heal_direct`,
        // `assassinate_direct`, `mount_direct` on|off (game/DirectAsk.h, docs/OPENXR-ONLY.md step 3), and the
        // mod's own X and Y: `finisher_direct`, `counter_direct`, `dodge_counter_direct`,
        // `execution_direct`, `end_suffering_direct`, `mushin_x_direct`, `heavy_direct` (step 4);
        // the game's block and parry: `block_direct` (step 5, game/DirectBlock.h); the crouch
        // asked of the game's own toggle: `crouch_direct` (step 1, xr/PadInject.h CrouchAsk); the
        // intent layer (step 6, xr/Intents.h): `intents`, `input_edges`, `crouch_putaway`,
        // `xy_keep`, `crouch_fast`, `focus_on_input`.
        L"vr_input.txt",
        // The Big Crunch's occupation (Occupation.h, docs/CRUNCH-OCCUPATION-RESEARCH.md): the
        // read-only dump, and the whole map put under Mongol control on each load.
        L"occupation_dump.txt", L"crunch_occupy.txt",
        // The village editor's capture (VillagesCapture.h, docs/VILLAGES.md): the villages, fortresses and
        // vendors the mod has read, written beside the territory book; both stick clicks log a spot.
        L"villages_capture.txt",
        // Every fast-travel location shown discovered on the map for the session, at runtime only
        // (the save's task graph is handed the real values; the save folder is backed up first);
        // dry, kinds <Kind...>, skip <Kind...>, off (FastTravelUnlock.h, docs/FAST-TRAVEL-UNLOCK.md).
        L"unlock_fast_travel.txt",
        // The fortress loop's first slice (Fortress.h, docs/FORTRESS.md): the fortresses near
        // Jin and their garrisons logged (probe, or an empty file), and the counter-attack on a
        // fortress just liberated (counter).
        L"fortress.txt",
        // Raids and retaking (Raids.h, docs/RAIDS.md, Big Crunch 0.2c): a freed camp raided now and then,
        // telegraphed by smoke and a headset message; defend it or it is retaken.
        L"raids.txt",
        // Overrun (Overrun.h, docs/STORY-STAMP.md): camps occupied (only into the mod's save, or with
        // allow_original_save), towns garrisoned, friendly pools capped and villagers refused; the
        // mod ships it on (camps towns no_friendlies), each part its own word.
        L"overrun.txt",
        // 0.2b liberation (Liberation.h, docs/LIBERATION.md): the territory book (one file per
        // game slot beside the saves), clearing and freeing camps, a region's village freed with
        // its camps and its villagers let back; the mod ships it on. Words: off, no_repopulate,
        // villagers, clear/leave/camp/region/town <m>.
        L"liberation.txt",
        // Fortress reactions (FortressReact.h, docs/FORTRESS-REACT-RESEARCH.md): failed attempts
        // fortify a place (levels 1-3: more Mongols, smoke, alarm, a counter wave); freed places
        // restored (villagers, then shops; Komatsu and Azamo); in the shipped defaults. Words: off,
        // probe, no_restore, no_fortify, no_death, no_cleared, people/shops/grow/oni/wave/range/...
        L"fortress_react.txt",
        // The quest book (QuestBook.h, docs/QUEST-ACTS-RESEARCH.md): raids and dug-in places as
        // quests, the mod's own war phase (tsushimavr_quests.ini beside the mod's saves), one voice
        // for their banners, the war table's "Tales"; in the shipped defaults. Words: on, off,
        // alert/no_alert, journal/no_journal, banner/no_banner (the game's own banner with our text),
        // banner_tale (dev), pin/no_pin (the guiding wind at the picked quest), tales/no_tales
        // (the game's own tales read, docs/TALES-BRIDGE.md), tales_follow/no_tales_follow (the
        // picked camp followed as the game's own tale), hide_game_tales/show_game_tales (the game's
        // main, side and mythic tales off its journal), probe (dev: the game's text ids), hud, map.
        L"quests.txt",
        // Legends gear in single player (GearGame.h, docs/LEGENDS-GEAR.md): enemies drop kunai and
        // smoke-bomb pouches and katana perks, worn by body slot or kept in the hip satchel, saved
        // to tsushimavr_gear.json: on with no file, "off", "probe" (the game's augments, read only).
        L"gear.txt",
        // Equipment persistence (EquipmentGame.h, docs/EQUIPMENT-PERSISTENCE.md): a record of what
        // Jin had and where beside each game save, applied when that save loads (the tanto put back
        // where it lay): on with no file, "off", "probe" (logged, nothing applied), radius/pickup/timer.
        L"equipment.txt",
        // The title's background in the Legends red in the headset: legends with no file,
        // "game" in it keeps the katana in the grass (docs/MAIN-MENU.md).
        L"title_background.txt",
        L"boot_menu.txt",  // retired 2026-12-07: ignored (the mod logs it), no pause menu after the load
        L"standoffs.txt",  // retired 2026-12-08: ignored (the mod logs it); challenge.txt replaced it
        // Legends' real menu scene behind the title (off with no file): probe logs the warps,
        // legends warps the title to the island with Legends' menu mission, mission adds that
        // mission to the title's world (docs/MAIN-MENU.md).
        L"title_scene.txt",
        // Big Crunch 0.2 (docs/BIG-CRUNCH-0.2.md): the read-only probe of the game's systemic
        // encounters, roads and every task (systemic_dump_N.log, systemic_tasks_N.csv), and
        // Jin's buffs (damage_taken, guard_taken, resolve_gain, stat lines). Both off with no file.
        L"systemic_dump.txt",
        // The game's own menus, read only (docs/GAME-MENU.md): `probe` logs its screens, menus,
        // pause counts, focus and lit rows and tabs as they change; Ctrl+F10 writes
        // game_menu_dump_N.log. Off with no file.
        L"game_menu.txt",
        L"jin_buffs.txt",
        // The big jump (BigJump.h): on (shipped) or off; height <x>, double on|off,
        // double_height <x>, fall_damage on|off.
        L"jump.txt",
        // The war table (Big Crunch 0.2d, docs/WAR-TABLE.md): the in-game VR menu's War page,
        // upgrades from freed villages, loadouts; words off, no_buffs, no_upgrades, unlock_all,
        // loadout <class>. The mod ships it on.
        L"wartable.txt",
        // The VR inventory (docs/VR-INVENTORY-RESEARCH.md): the in-game VR menu's Equipment page
        // with the game's counts and slots (read only) and the mod's gear (wear, stash, drop), and
        // the game's Gear tab sent to it. `game` leaves the Gear tab alone, `probe` logs only,
        // `off` reads nothing. The mod ships it on; it never writes the game's save.
        L"inventory.txt",
        // Inventory v2 (docs/INVENTORY-3D.md, ItemModelGame.h): the Equipment page's pieces as their own
        // game models, read from this install at runtime (nothing copied), in the menu's ink look; `off`
        // keeps the words. The mod ships it present.
        L"item_models.txt",
        // Equipment v2 (docs/MACRO-LOOP.md 4, GearForge.h): drops with 1 to 3 perks by rarity, and the
        // smith's work on the item pages (upgrade, reroll, salvage into materials); `off` keeps one perk
        // a drop and no smith's work. The mod ships it present.
        L"perks.txt",
        // The samurai creator (docs/SAMURAI-CREATOR-RESEARCH.md, SamuraiCreator.h): the in-game VR
        // menu's Samurai page (Head: hair, beard, band; class look, mask, helmet, the voice: Sounds), the view out
        // of the body while it is shown, the look per save slot in tsushimavr_look.json. Words: off,
        // preview on|off, preview_distance, preview_side, preview_orbit, preview_time, sounds
        // on|off|test (the voice row; `test` adds the old hero_outfit try), voice on|barks|off (the
        // game's hero lines to the class voice or silence; HeroVoice.h), grunts off|breaths|on (the
        // game hero's efforts and breathing dropped, or only the efforts, or kept; HeroGrunts.h),
        // classsounds on|pack|off (development, absent by default: the class's own efforts from a small
        // bank the mod builds from the install, ClassBank.h; `pack` the old package request), set <row>
        // <key> <meshes>, body hero|heroine (the Legends heroine's model from the next load, only while the
        // VR body maps her rig; not by default).
        // The mod ships it on; it never writes the game's save.
        L"creator.txt",
        // The story stamp (docs/STORY-STAMP.md): `probe` logs every task's state change once a
        // second, read only (story_probe_N.log, story_tasks_N.csv); `voices` logs each voice line
        // the game loads, once (docs/OWN-STORY.md); `stamp` (with `dry`, `nogifts`, `noshore`)
        // stamps a New game in the mod save folder to the shore after the bridge, backing the save
        // folder up first (TsushimaVR Save\backup-<time>, kept by the uninstaller); `at_grant`
        // (the default with `stamp`: the spirit start) waits for the beach ride's gear grant, fades
        // to black, stamps, moves Jin to the shore and fades back in; `at_start` stamps at once.
        // Off with no file.
        L"story.txt",
        // The vengeful spirit (docs/SPIRIT-RESPAWN.md): after the spirit start, the Legends spawn-in
        // effect on Jin at each spawn (`spawn_fx legends|legends_only|smoke|off`: the hero's own
        // effect, the game's smoke bomb as the fallback; `effect <hex|name>`, `delay <ms>`,
        // `wake on|off`; `sound legends|bomb|off`, `sound_event <hex|name>`: the Legends spawn-in
        // sound instead of the bomb's), death final (`final_death on|off`: the game's revive never offered), and
        // `hard` (the weapons dropped at a death stay where they fell). The mod ships it on.
        L"spirit.txt",
        // Placing Jin (docs/PLACE-JIN.md): "x y z" or "x y z yaw" (cm, degrees) moves him there
        // once each time the file's text changes in the game, as the game's own warp places him,
        // held until the ground there is found. Off with no file.
        L"place.txt",
        // Battlefield dead (docs/BATTLEFIELD-DEAD.md): the game's pool of roadside dead opened up
        // (dead_spacing, dead_cap; nodead keeps the game's; VR only; the mod ships it on), and
        // `probe` logs the dead pools and the objects near Jin, read only, in VR and flat
        // (battlefield_probe_N.log).
        L"battlefield.txt",
        // Spawn zones (docs/SPAWN-ZONES.md, SpawnZones.h): enemy groups and the dead at marked and
        // automatic places (map locations, roads), made by the game's own systemic spawn; the mod
        // ships it on. Words: zone <name> <x> <y> <z> [radius kind count respawn facing], auto,
        // live, near, far, spacing, dead_proxies. Ctrl+F7 or the war table marks a zone.
        L"zones.txt",
        // Legends enemies in normal fights: the game's enemies swapped to their Oni archetypes
        // (off with no file; chance, only, probe; docs/LEGENDS-ENEMIES.md).
        L"legends_enemies.txt",
        // Jin's appearance (docs/JIN-APPEARANCE.md): `probe` logs his rig's joints by name, the
        // Legends gender and his head, hair and body groups, read only; off with no file.
        L"appearance.txt",
        // Oni groups beside the game's Mongols, through the spawn system (off with no file; the
        // mod ships it on: groups, size, every, near, far, kind; OniGroups.h).
        L"oni.txt",
        L"mushin_sound.txt",  // the focus's game sounds: event, RTPC and state IDs (docs/GAME-SOUND.md)
        L"mushin_wind.txt",  // the focus's gust of the game's wind and the breath; on without it (MushinWind.h)
        L"mushin_layers.txt",  // what keeps real time in the focus: "<layer> slow|real" lines (MushinLayers.h)
        L"sunshine.txt",  // the Eternal Sunshine switch: the world's clock held in daytime, Clear weather (Sunshine.h)
        L"legends_world.txt",  // Legends' world look: `red` near Oni-held camps, `probe` (LegendsWorld.h)
        L"sound_block.txt",  // the game's events the mod mutes: the attack warnings (docs/GAME-SOUND.md)
        L"skip_candidate.txt",  // hold A opens the pause menu for the game's own skip (CUTSCENE-SKIP.md)
        L"floating_screen.txt",  // the floating UI's screen: its numbers (docs/FLOATING-UI.md)
        L"react_solo.txt", L"recenter.txt", L"rein_mount.txt", L"ride_camera.txt", L"ride_steer.txt",
        L"riding_hide.txt", L"training_mode.txt",
        L"eye_anchor.txt", L"eye_sphere_hide.txt",  // the eye anchor: its numbers, and the head hidden by its sphere (docs/EYE-ANCHOR.md)
        L"unsupported_build.txt", L"view_patch.txt",
        // native_stereo.txt is a setting (Picture, NativeStereoChoices) since 2026-12-09.
        L"native_stereo_try.txt",  // written by the mod: native_stereo.txt `on`'s crash guard in its first stretch (docs/NATIVE-STEREO.md B5)
        L"native_stereo_failed.txt",  // written by the mod: why native stereo failed (it closed the game); the launcher shows it once
        L"game_depth.txt",     // the gadget meshes behind the game's surfaces (docs/GADGET-RENDER-PLAN.md)
        L"cutscene_dof.txt",  // the game's depth of field in Jin's eyes in cutscenes (SteadyRender.h)
        L"view_near.txt",  // the near plane of the mod's views, on at 15 cm without it (ViewNear.h)
        L"sneak.txt",  // the crouch keeper's numbers, on without it (docs/SNEAK.md)
        L"lean_body.txt",  // the spine lean's limit and fade, and the eye's guard, on without it (docs/LEAN-AND-BODY.md)
        L"collar.txt",  // the cap over Jin's neck opening, on without it (docs/LEAN-AND-BODY.md)
        L"anchor_bubble.txt",  // the view on his neck base, the head in a bubble; on without it (docs/CAMERA-ANCHOR.md)
        L"body_cull.txt",  // his head shown, only what is in the view cone hidden; off without it (docs/BODY-CULL-PLAN.md)
        // Jin's Resolve kept at its maximum, for tests; off without it (InfiniteResolve.h). Not a
        // setting: the owner wants no development "infinite anything" in the players' settings.
        L"infinite_resolve.txt",
        // The combat sting's numbers: ms, strength, tint, rearm, inner, outer, off (COMBAT-ENTRY-FX.md);
        // on without it (no_combat_fx.txt is the setting).
        L"combat_fx.txt",
        // The peripheral cues all left out whatever peripheral_cues.txt says (an A/B of all of
        // them; docs/HUD-PERIPHERAL-CUES.md 9).
        L"no_peripheral_cues.txt",
        // Native stereo's own profile: grass, flowers, sun shadows, the near cascades and the LOD
        // scale used only while native stereo's pairs run (StereoProfile.h, NATIVE-STEREO.md
        // B13-profile); its defaults without it. Shipped written out.
        L"stereo_profile.txt",
    };
    return all;
}

// The mod's switch files, for the developer's read-only list and docs/MOD-SETTINGS.md (the
// launcher never writes them: the mod owns its settings, 2026-12-10). The Debug tab's rows
// come last, from DebugSwitches().
inline const std::vector<Setting>& Settings() {
    static const std::vector<Setting> all = [] {
    std::vector<Setting> list = {
        // Sword and scabbard
        {Tab::Sword, L"no_sword_draw.txt", Kind::Off, L"Draw, put away and drop the katana by hand", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"realistic_grab.txt", Kind::On, L"Realistic grab (within 45 cm) instead of force pull", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"force_pull_speed.txt", Kind::Numbers, L"Force pull speed (cm/s)", 1, {290.0f}, {20.0f}, {1000.0f}, Rule::None, false, false},
        {Tab::Sword, L"sword_weight.txt", Kind::Numbers, L"Blade weight (0 is off, 1 is normal)", 1, {1.0f}, {0.0f}, {2.0f}, Rule::None, false, false},
        {Tab::Sword, L"no_ground_rays.txt", Kind::Off, L"Dropped items lie along the ground", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"no_blade_stick.txt", Kind::Off, L"The katana can stick in the ground", 0, {}, {}, {}, Rule::None, false, false},
        // The owner (2026-12-06): "better gravity simulation" for thrown and dropped weapons.
        // On by default (no file); not headset-tested yet.
        {Tab::Sword, L"weapon_physics.txt", Kind::Choice, L"Weapon physics: a thrown or dropped katana, tanto or scabbard spins, bounces off walls and the ground by what they are, slides and settles, and sticks point first in earth and wood", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &WeaponPhysicsChoices()},
        {Tab::Sword, L"physical_sword.txt", Kind::On, L"The drawn katana stops at solid things", 0, {}, {}, {}, Rule::None, false, true},
        // On by default (the owner's rule of 2026-12-03); not headset-tested yet (docs/BLADE-WIPE.md).
        {Tab::Sword, L"blade_wipe.txt", Kind::On, L"Clean the blade: flick it (the tip snapping down) to fling the blood off; the free hand's trigger, or the spine drawn along the other arm, wipes the blade and the hilt", 0, {}, {}, {}, Rule::None, false, true},
        // The tanto (docs/TANTO.md): on by default (the owner's rule); not headset-tested yet.
        // Its words ("reach 12", "neck 20", "damage 0.5", ...) are in Tanto.h.
        {Tab::Sword, L"tanto.txt", Kind::On, L"The tanto by hand: crouch and grip it at the waist, hold it to an unaware enemy's neck to assassinate", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Sword, L"no_sword_body.txt", Kind::Off, L"The drawn katana stops at your own body", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"no_highlight.txt", Kind::Off, L"Highlight on the scabbard", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Combat, L"no_arrow_assist.txt", Kind::Off, L"An arrow near an enemy is helped onto the target a little", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"no_heavy_swing.txt", Kind::Off, L"A big, hard swing is the game's heavy attack (Y)", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"no_sword_hold.txt", Kind::Off, L"Keep the sword in the moved hand", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Sword, L"no_sword_turn.txt", Kind::Off, L"Turn the sword and scabbard half way", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Sword, L"sword_curve.txt", Kind::Numbers, L"Blade curve: radius, and where it is level (cm)", 2, {600.0f, 16.0f}, {-10000.0f, -50.0f}, {10000.0f, 100.0f}, Rule::Curve, true, false},
        // Combat
        {Tab::Combat, L"real_hits.txt", Kind::On, L"Real swings of the katana hit enemies", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"physical_blocks.txt", Kind::On, L"Block and parry with the real blade: the blades meet by a magnet, a guard held in the attack's path blocks with a little damage through, parries by a swing into it (words: magnet_radius, magnet_strength, push_cm, hold_blocks, chip; the word guard brings plain blocks back)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"game_parry.txt", Kind::On, L"The blade makes the game's own blocks and parries (it presses LB)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"damage_by_hit.txt", Kind::On, L"Damage by how hard and where a swing hits", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"finishers.txt", Kind::On, L"About one enemy in three dies in one of the game's finishers; the others by your own cut, which opens the body for slicing (share: 0 none, 0.33, 1 every killing swing). A finisher you ask for always plays and counts toward the share: with both hands on the blade and the right trigger held, every strike is one, and on the head the beheading (words: share <0..1>, two_hand, two_hand_head, two_hand_reach <cm>, two_hand_behead quick|full)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"combat_pace.txt", Kind::On, L"Keep the game's own pace in a fight", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"blood.txt", Kind::Choice, L"Blood: Normal (no file: a quarter more than the game's own), Max (the blood before the beta: two and a half times the game's own) or None (no blood anywhere, for streaming; hits, cuts and dismemberment still work). Read live. The Blood pick under Play writes it and keeps the file's other words (blood <x>, size, katana, self_most and more: game/Blood.h)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &BloodChoices()},
        // The attack lunge (game/Lunge.h, docs/ATTACK-LUNGE.md): the mod ships it on; not
        // headset-tested yet. Its words (distance, time, min_speed, stop_short, ...) are in Lunge.h.
        {Tab::Combat, L"lunge.txt", Kind::On, L"Attack lunge: each sword swing or punch pushes you a little toward the enemy you fight (never with the bow)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"animal_hits.txt", Kind::On, L"Real cuts and stabs hit animals", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"prop_hits.txt", Kind::On, L"Real cuts break crates, pots and lanterns", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"arrow_deflect.txt", Kind::On, L"Swat arrows away with the blade", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"no_block_effects.txt", Kind::Off, L"Sparks and a push when the blade blocks", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Combat, L"sparks.txt", Kind::On, L"Sparks where the blade meets something solid. Words for their look: glow, bright, flash, embers, size", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"recoil.txt", Kind::On, L"Blocks push the blade and hand back by the enemy's weapon", 0, {}, {}, {}, Rule::None, true, true},
        // Owner, 2026-12-03: six melee enemies may swing at once (the game's cap is 1), and the
        // third number (archers with melee) stays off: an arrow wave holds every melee enemy back.
        // Owner, 2026-12-15: "attack you 33% more concurrently": at once 6 -> 8, the melee
        // budget 8 -> 11 and the crowd 8 -> 11 (x1.33, so the wave has the attackers for it).
        {Tab::Combat, L"more_attackers.txt", Kind::On, L"More enemies attack at once (up to 8 swinging together, melee budget 11, up to 6 archers; the archers shoot in the melee waves too)", 0, {}, {}, {}, Rule::None, false, true, "11 8 0 1 11 3 8 4\narchers join\n"},
        {Tab::Combat, L"more_enemies.txt", Kind::On, L"More enemies in the open world, groups tripled", 0, {}, {}, {}, Rule::None, false, true},
        // On by default (the owner's rule of 2026-12-03); not headset-tested yet
        // (docs/INTRO-HORDE.md). The owner's call for the intro's beach (2026-12-04): more
        // enemies, no extra allies, the allies there dying, the player outnumbered.
        // "<enemies> <cap> <ratio> <min fps> <min allies> <wave> <gap> <most> <ally harm> <keep>".
        {Tab::Combat, L"intro_horde.txt", Kind::On, L"Story battles: more enemies, the allies fall", 0, {}, {}, {}, Rule::None, false, true, "10 14 1 72 3 2 8 20 100 1\n"},
        {Tab::Combat, L"vr_bow.txt", Kind::On, L"VR archery: draw the bow with the hands, aim along them", 0, {}, {}, {}, Rule::None, false, true},
        // The owner (2026-12-06): the quiver where the grip takes arrows, its arrows the count.
        // On by default (every gameplay feature ships on); not headset-tested yet.
        {Tab::Combat, L"quiver_mesh.txt", Kind::On, L"The quiver sits where the right grip takes arrows, and shows as many arrows as you have (none left: none taken)", 0, {}, {}, {}, Rule::None, false, true},
        // The challenge (docs/CHALLENGE.md), which replaced the scripted standoff (standoffs.txt,
        // retired 2026-12-08, owner bout 232). On by default (the owner's rule of 2026-12-03:
        // every gameplay feature ships on); not headset-tested yet.
        {Tab::Combat, L"challenge.txt", Kind::On, L"Challenge: hold the scabbard and rest the left thumb on the thumb rest (0.4 s sheathed, 1 s drawn) to call the enemies in front to you and gain one more Ki, filled, for the Iai Flash (a fast draw from the scabbard; each kill by it costs 1 Ki and slows the world, where every fast stroke flashes again). The extra Ki goes when that slow motion ends. A challenge in a fortified place calls its Oni and their leader; beat them to free it. A won challenge terrifies the enemies left near", 0, {}, {}, {}, Rule::None, false, true},
        // Mushin, Jin's first ability (the owner, 2026-12-04; docs/MUSHIN.md). On by default
        // (every gameplay feature ships on); not headset-tested yet.
        {Tab::Combat, L"mushin.txt", Kind::On, L"Mushin: a weapon in hand, the other hand a fist (or on the handle), both at the ribs, thumbs on the thumb rests, held a moment: the world slowed; the stance again or sheathing ends it", 0, {}, {}, {}, Rule::None, false, true},
        // Raiken (2026-12-11, the owner; docs/RAIKEN.md): Mushin for the fists. On by default
        // (every gameplay feature ships on); not headset-tested yet.
        {Tab::Combat, L"raiken.txt", Kind::On, L"Raiken: both fists at the ribs, thumbs on the thumb rests, held a moment: Mushin for the hands (the world slowed, every punch at an enemy dashes you into it, lightning on your body); the stance again ends it", 0, {}, {}, {}, Rule::None, false, true},
        // Ibuki (2026-12-11, the owner; docs/IBUKI.md): the breath that fills Ki. On by default
        // (every gameplay feature ships on); not headset-tested yet.
        // The enemy voices in the slow motion (2026-12-14, the owner: "everything sounds slowed
        // down except the enemies"; VoiceSlowLogic.h). On by default (the owner's rule); not
        // headset-tested yet.
        {Tab::Combat, L"voice_slow.txt", Kind::On, L"Slow voices: in Mushin and the parry's slow motion, the enemies' shouts slow down with the rest of the world", 0, {}, {}, {}, Rule::None, false, true},
        // A held shield's own sounds (2026-12-17, the owner; ShieldSound.h). On by default (the
        // owner's rule); not headset-tested yet.
        {Tab::Combat, L"shield_sounds.txt", Kind::On, L"Shield sounds: a strike your shield stops, and your shield bash, sound like a shield, not like the katana", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"ibuki.txt", Kind::On, L"Ibuki: both fists at the ribs, thumbs OFF the thumb rests, nothing in either hand, held still a moment while Ki is not full: Ki fills at once, with a wind pulse from your body", 0, {}, {}, {}, Rule::None, false, true},
        // 雷 Ikazuchi (2026-12-16, docs/JUTSU-TREE.md 2.3; Ikazuchi.h): the lightning jutsu of the
        // Elements school (the left hand forward twice), in place of Hachiman's Fury.
        // On by default (every gameplay feature ships on); not headset-tested yet.
        {Tab::Combat, L"ikazuchi.txt", Kind::On, L"\x96F7 Ikazuchi: after its sign, point a hand at an enemy (a thin line shows who) and pull a trigger: a bolt of lightning strikes them for two strikes' damage and stuns them and any enemy close by. Two hands: twice the damage", 0, {}, {}, {}, Rule::None, false, true},
        // Shuradō: Kanashibari (2026-12-14, the owner's design; Kanashibari.h): the secret jutsu, a
        // beta preview. Its sign is never shown. On by default; not headset-tested yet.
        {Tab::Combat, L"kanashibari.txt", Kind::On, L"\x26E9 Shurad\x014D: Kanashibari: a secret jutsu (preview). The onry\x014D can take its enemies to the realm they sent it to. Find the sign", 0, {}, {}, {}, Rule::None, false, true},
        // Urami and Sumigakure (2026-12-17, docs/JUTSU-TREE.md; Urami.h, Sumigakure.h). On by default; not
        // headset-tested yet.
        {Tab::Combat, L"urami.txt", Kind::On, L"Urami: the jutsu's grudge on your blade. Every cut marks an enemy; the third mark bursts and stuns. Unticked: Chi-Homura's healing fire", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"sumigakure.txt", Kind::On, L"Sumigakure: the jutsu's ink smoke. For 8 seconds enemies hardly notice you, until you strike, sprint or cast again. Unticked: the smoke alone", 0, {}, {}, {}, Rule::None, false, true},
        // The Spirit school's shield and heal (2026-12-17; Gofu.h, Hitodama.h). On by default (every
        // gameplay feature ships on); not headset-tested yet.
        {Tab::Combat, L"gofu.txt", Kind::On, L"Gofu, a jutsu: paper talismans circle you, and each one takes a blow meant for you", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"hitodama.txt", Kind::On, L"Hitodama, a jutsu: soul flames flow into you and heal a quarter of your health", 0, {}, {}, {}, Rule::None, false, true},
        // Onibi and Tsukumo (2026-12-17, docs/JUTSU-TREE.md; Onibi.h, Tsukumo.h). On by default; not
        // headset-tested yet.
        {Tab::Combat, L"onibi.txt", Kind::On, L"Onibi: the jutsu's ball of ghost fire burns over your open palm until you throw it. Your own throw decides its way; it bends into an enemy near that line", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"tsukumo.txt", Kind::On, L"Tsukumo: the jutsu's spirit kunai circle you and strike one by one, at the enemy you look at, or the nearest one who fights you", 0, {}, {}, {}, Rule::None, false, true},
        // The jutsu loadout (2026-12-14, the owner: "create your own samurai jutsu setup";
        // JutsuLoadout.h). On by default (every gameplay feature ships on); not headset-tested yet.
        {Tab::Combat, L"jutsu_loadout.txt", Kind::On, L"Jutsu loadout: only the jutsu equipped on the VR menu's Jutsu page can be cast (6 slots, all you have equipped at first). Unticked: every jutsu casts", 0, {}, {}, {}, Rule::None, false, true},
        // The skill tree (2026-12-17; SkillTree.h, docs/JUTSU-TREE.md 4). On by default; not
        // headset-tested yet.
        {Tab::Combat, L"skill_tree.txt", Kind::On, L"Skill tree: kills, elites, challenges and freed camps earn Tama; spend it on the VR menu's Skills page on skills of four schools, and set each jutsu's signs there (Signs). The jutsu you have are yours from the start. Unticked: no tree, the page as before", 0, {}, {}, {}, Rule::None, false, true, "on\n"},
        // The guard rework (2026-12-15; EnemyGuard.h, docs/ENEMY-DEFEND.md): `ai` makes the
        // enemy's own raised guard stop the blade where the blade meets it; no forced pose.
        {Tab::Combat, L"enemy_guards.txt", Kind::On, L"Enemies guard for real: their raised guard stops the blade where it meets their weapon or shield (ai); a firm swing cuts through (cut: the power it needs, 1 = 2500 cm/s)", 0, {}, {}, {}, Rule::None, false, true, "ai\n"},
        // Guards wear, react and break (GuardStagger.h, 2026-12-17); not headset-tested yet.
        {Tab::Combat, L"enemy_react.txt", Kind::On, L"Enemy reactions: one answer to each swing and one outcome that matches what they play. The game's own guard when it is up; else the defence each class can show (guard, soft parry, sidestep), started as you swing. A fresh enemy takes the first blow, then defends; archers never guard or parry; nobody dodges a swing that cannot reach. An enemy may break off an attack to parry or guard, and strikes back at once after a parry or a dodge. A struck enemy reels the way the blow drove them, and the hit is heard (the game's own flesh sound when the game plays none) (words: reach, alert, defend, archer, dodge_gap, first, parry, repeat, most, chase, dodge_cm, safe, front, hurt_way, hurt_sound, flinch, break_off, counter)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"guard_stagger.txt", Kind::On, L"Stagger: solid hits on an enemy's guard or shield make them react and wear the guard down until it breaks; then they are open, and can be finished", 0, {}, {}, {}, Rule::None, false, true},
        // The struck bone goes with the blow (BoneGive.h, 2026-12-17); not headset-tested yet.
        {Tab::Combat, L"hit_react.txt", Kind::On, L"Hit reactions: an enemy's body gives where you hit it: the head snaps, a shoulder twists, the shield arm is knocked aside, a knee buckles; harder hits push further, brutes give less", 0, {}, {}, {}, Rule::None, false, true, "on\n"},
        // An enemy's shield is solid for the drawn blade (ShieldStop.h, 2026-12-17); not headset-tested yet.
        {Tab::Combat, L"shield_stop.txt", Kind::On, L"Solid shields: an enemy's shield stops your blade at any speed, whether they guard or not; a swing round it lands", 0, {}, {}, {}, Rule::None, false, true},
        // The drawn blade stops in an enemy's body (BladeBody.h, 2026-12-17); not headset-tested yet.
        {Tab::Combat, L"blade_body.txt", Kind::On, L"Solid enemies: your blade bites into an enemy and stops there, a stab goes in and has to be drawn out, a slow blade rests on them; a killing cut goes through", 0, {}, {}, {}, Rule::None, false, true},
        // The owner, 2026-12-04: "you can cut through the enemy's guard. This is a buff for Jin."
        {Tab::Combat, L"no_guard_cut.txt", Kind::Off, L"Real hits cut through enemies' guards", 0, {}, {}, {}, Rule::None, false, false},
        // Not in the alpha's settings (the owner, 2026-12-03: no development "infinite anything").
        {Tab::Combat, L"infinite_arrows.txt", Kind::On, L"Arrows and other ammunition are never used up (only with ki.txt `gadgets ammo`; else gadgets cost Ki)", 0, {}, {}, {}, Rule::None, false, false, "all\n"},
        // Enemies and VR swings (2026-12-03; on by default: the owner's tailored setup).
        {Tab::Combat, L"fake_attack.txt", Kind::On, L"Enemies react to VR swings as to the game's own attacks", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"fake_guard.txt", Kind::On, L"Enemies take VR swings in their paired reactions (guard, stagger)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"fake_events.txt", Kind::On, L"Enemies answer the end of each VR swing (they may raise their guard)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"enemy_dodge.txt", Kind::On, L"Enemies sidestep VR swings with their own dodge: chance, cooldown (ms), rule type, sidestep (1 or 0)", 0, {}, {}, {}, Rule::None, true, true, "1 900 0\n"},
        {Tab::Combat, L"window_sparks.txt", Kind::On, L"Sparks in the game's window too (for recordings)", 0, {}, {}, {}, Rule::None, true, false},
        // The owner's view (2026-12-03, the alpha's settings are the owner's own): the head
        // anchor's fallback (where the view goes from the game's chase camera when Jin cannot
        // be read: forward, LEFT and up in that camera's axes), and the stereo's half spacing
        // and toe-in (the old alternate-frame path's; today's stereo takes the headset's own).
        // Auto calibration measures the first three (docs/AUTO-CALIBRATION.md).
        {Tab::Picture, L"camera_boom.txt", Kind::On, L"Head anchor fallback: forward from the game camera (cm)", 0, {}, {}, {}, Rule::None, true, true, "300\n", true},
        {Tab::Picture, L"camera_eye.txt", Kind::On, L"Head anchor fallback: left (cm)", 0, {}, {}, {}, Rule::None, true, true, "70\n", true},
        {Tab::Picture, L"camera_up.txt", Kind::On, L"Head anchor fallback: up (cm)", 0, {}, {}, {}, Rule::None, true, true, "60\n", true},
        {Tab::Picture, L"stereo_ipd.txt", Kind::On, L"Stereo half spacing (cm)", 0, {}, {}, {}, Rule::None, true, true, "0.01\n"},
        {Tab::Picture, L"stereo_toe.txt", Kind::On, L"Stereo toe-in (degrees)", 0, {}, {}, {}, Rule::None, true, true, "0.05\n"},
        // Hands
        {Tab::Hands, L"anchors.txt", Kind::On, L"Hands use the game's grips on the hilt and scabbard", 0, {}, {}, {}, Rule::None, false, true},
        // On by default (the owner's rule of 2026-12-03); not headset-tested yet.
        {Tab::Hands, L"no_rein_anchors.txt", Kind::Off, L"Hands go onto the reins that a grip holds (with the reins)", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Hands, L"no_reins_follow_hands.txt", Kind::Off, L"The reins follow your hands (off: the hands go to the saddle)", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Hands, L"hand_touch.txt", Kind::On, L"Hands stop at solid things", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"self_touch.txt", Kind::On, L"Empty hands stop at your body, each other and the sword", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"open_hand.txt", Kind::On, L"Empty hands are open", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"fingers.txt", Kind::On, L"Fingers get ready for surfaces", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"thumb_rest.txt", Kind::Choice, L"Thumb rest: Yes (your controllers have one) or No (they don't: every thumb-rest gesture uses your thumb resting on the stick, touched, not pressed). The mod never switches by itself; the launcher warns under Play when your controllers report otherwise. The Controls page's Thumb rest pick writes it", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &ThumbRestChoices()},
        // PSVR2 (2026-12-14, docs/PSVR2.md): experimental, no PSVR2 in-house.
        {Tab::Hands, L"controller.txt", Kind::Choice, L"\U0001F9EA Controller: Auto looks for PSVR2 Sense controllers; Sense (PSVR2) says they are. With Sense: a held sword's grip has a little margin, touch buzzes need a squeeze, and the right hand draws. Sense controllers have no thumb rest: set Controls, Thumb rest to No (the thumb on the stick); the launcher warns until you do", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &ControllerChoices()},
        {Tab::Hands, L"handedness.txt", Kind::Choice, L"\U0001F9EA Handedness: the hand that draws the sword from its scabbard (Auto: whichever grips the hilt, or Right on PSVR2)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &HandednessChoices()},
        {Tab::Hands, L"no_sense_fixes.txt", Kind::Off, L"\U0001F9EA PSVR2 Sense fixes (with Sense controllers only)", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Hands, L"no_controls_card.txt", Kind::Off, L"The first-run controls card opens by itself once (Settings in the VR menu has it)", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Hands, L"map_scroll.txt", Kind::Choice, L"Map scroll: grip the small scroll on your right side, above the smoke bomb, with the right hand to open the game's map, let go to close it (or on the right forearm, with the left hand; or the right thumb alone on its rest at the quiver). A free hand's grip at the right ear holds the focused hearing; the word focus_grip off in the file turns that off", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &MapScrollChoices()},
        {Tab::Hands, L"torso_gadgets.txt", Kind::On, L"Take the healing gourd, kunai, sticky and smoke bombs from your body with the grips", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"multi_hold.txt", Kind::On, L"Hold more than one: grip a kunai on your forearm or an arrow at the quiver, then each trigger press adds one between your fingers; they throw or shoot together in a fan", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Hands, L"kunai_pose.txt", Kind::On, L"Fingers close on the kunai: the hand opens to pinch at your forearm, then holds one, two or three between the fingers", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Hands, L"back_slot.txt", Kind::Choice, L"Back slot: let go of a taken enemy weapon behind your right shoulder to carry it on your back (a sword and a shield each have their own place; a shield also from behind your left shoulder); grip there to take it again", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &BackSlotChoices()},
        {Tab::Hands, L"no_gadget_meshes.txt", Kind::Off, L"Show the gourd, kunai and bombs on your body and in your hand", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Hands, L"no_touch_haptics.txt", Kind::Off, L"Controllers buzz when a hand touches something", 0, {}, {}, {}, Rule::None, false, false},
        // The owner (2026-12-04): in combat, feel the contact and the impacts, never a
        // telegraph (docs/HAPTICS.md). On by default (no file); not headset-tested yet.
        {Tab::Hands, L"haptics.txt", Kind::Choice, L"Combat haptics: feel contact and impacts (the blade turning, blocks by how good the guard was, hits, damage)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &HapticsChoices()},
        // The owner (2026-12-04): the guide in the headset too, the start of the VR menu
        // (docs/VR-MENU.md). On by default; not headset-tested yet.
        {Tab::Hands, L"no_vr_menu.txt", Kind::Off, L"Motion controls guide in game: it opens by itself once, after the prologue (the prayer clap is now the seal stance's)", 0, {}, {}, {}, Rule::None, false, false},
        // The owner (2026-12-04, after the menu's test): a prayer animation while it is open
        // (game/PrayerPose.h). On by default; not headset-tested yet. Since the hand signs
        // (2026-12-07) it only came with a clap's opening, so it no longer shows; kept for a
        // sign's opening later.
        {Tab::Hands, L"no_prayer_pose.txt", Kind::Off, L"While the motion controls guide is open, the samurai's hands are held together in prayer", 0, {}, {}, {}, Rule::None, false, false},
        // Body
        {Tab::Body, L"no_jin_arms.txt", Kind::Off, L"The samurai's arms follow yours", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_body_follow.txt", Kind::Off, L"The samurai's chest and spine follow", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_leg_follow.txt", Kind::Off, L"The samurai's legs follow", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_body_turn.txt", Kind::Off, L"The samurai's body turns with you", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_walk_turn.txt", Kind::Off, L"The samurai turns toward where you walk", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_reach_buffer.txt", Kind::Off, L"The samurai's arms can stretch a little", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"show_head.txt", Kind::On, L"Show the samurai's head", 0, {}, {}, {}, Rule::None, true, false},
        // Parts of his head left out of your view only, his shadow keeping them (the beta's
        // hair/mask/helmet toggles, docs/HEADWEAR.md). For a shown head; not headset-tested yet.
        {Tab::Body, L"hide_hair.txt", Kind::On, L"With the head shown: hide the hair from your view (the shadow keeps it)", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Body, L"hide_mask.txt", Kind::On, L"With the head shown: hide the mask from your view (the shadow keeps it)", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Body, L"hide_helmet.txt", Kind::On, L"With the head shown: hide the helmet or hat from your view (the shadow keeps it)", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Body, L"eye_offset.txt", Kind::Numbers, L"Eyes from the head joint: forward, up (cm)", 2, {0.0f, 8.0f}, {-50.0f, -50.0f}, {50.0f, 50.0f}, Rule::None, true, false},
        // Auto calibration (docs/AUTO-CALIBRATION.md): the prompt on the first start, until one
        // succeeds (the owner, 2026-12-12; later the VR main menu's Recalibrate), the gesture at
        // any time (an option), and the reach scale it writes.
        {Tab::Body, L"no_calibration_prompt.txt", Kind::Off, L"Calibrate on first start", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"auto_calibrate.txt", Kind::On, L"Auto calibration", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"reach.txt", Kind::Numbers, L"Reach scale", 1, {1.0f}, {0.75f}, {1.3f}, Rule::None, true, false},
        {Tab::Body, L"hand_offset.txt", Kind::Numbers, L"Controller to wrist: length, depth (cm)", 2, {2.0f, 3.0f}, {-30.0f, -30.0f}, {30.0f, 30.0f}, Rule::None, true, false},
        // forearm-twist (2026-12-14, game/ForearmTwist.h): the forearm shares the hand's roll.
        {Tab::Body, L"forearm_twist.txt", Kind::On, L"Forearms turn with your wrists (no twisted wrist when you roll a hand)", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"elbow_lift.txt", Kind::Numbers, L"Wrist bend that starts and ends the elbow lift (deg)", 2, {25.0f, 80.0f}, {0.0f, 0.0f}, {180.0f, 180.0f}, Rule::Apart5, true, false},
        // Movement, comfort and riding
        {Tab::Movement, L"room_scale.txt", Kind::On, L"Room scale: the samurai follows your real steps", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Movement, L"no_room_steps.txt", Kind::Off, L"The samurai's legs step as the body follows", 0, {}, {}, {}, Rule::None, false, false},
        // Room scale in the saddle (SaddleLead.h, 2026-12-07); not headset-tested yet.
        {Tab::Movement, L"no_saddle_lead.txt", Kind::Off, L"Room scale on the horse: your head stays in a box over the saddle", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_mount_lead_zero.txt", Kind::Off, L"Room scale: getting on or off the horse starts from where you are (no slide)", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_upright.txt", Kind::Off, L"Keep the samurai upright, with auto-centre", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_riding_upright.txt", Kind::Off, L"Keep the samurai upright on the horse", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_horse_back.txt", Kind::Off, L"Pull back on the horse to walk it backward", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"reins.txt", Kind::On, L"Hold the reins with your hands on the horse", 0, {}, {}, {}, Rule::None, false, true},
        // On by default (the owner's rule of 2026-12-03); not headset-tested yet.
        {Tab::Movement, L"no_rein_mount.txt", Kind::Off, L"Grab the reins to get on the horse; Y gets off", 0, {}, {}, {}, Rule::None, false, false},
        // The owner (2026-12-08): in range of his horse he just gets on, by walking or jumping
        // to it; hard right after getting off. On by default; not headset-tested yet.
        {Tab::Movement, L"auto_mount.txt", Kind::Choice, L"Get on the horse by walking or jumping to it (right after getting off it takes a few seconds)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &AutoMountChoices()},
        // The owner (2026-12-09): run by swinging the arms, faster than the sprint at full
        // effort. On by default; not headset-tested yet (docs/ARM-SWING-SPRINT.md).
        {Tab::Movement, L"arm_sprint.txt", Kind::Choice, L"Arm-swing sprint: swing both arms like running to move; past a run, the faster your arms the faster you run (firm swings 2.5x, all-out 3x; a quick burst is a dash)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &ArmSprintChoices()},
        {Tab::Movement, L"horse_sword.txt", Kind::On, L"Draw the katana by hand in the saddle", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Movement, L"dismount_draw.txt", Kind::On, L"Draw the katana by hand in the air (jumping off the horse)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Movement, L"no_climb_release.txt", Kind::Off, L"The game has the samurai's arms while climbing", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_roll_release.txt", Kind::Off, L"The game has the samurai's arms in a roll", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_thatch_hop.txt", Kind::Off, L"Hop off low thatched roofs", 0, {}, {}, {}, Rule::None, false, false},
        // Comfort (also on the Comfort page, which players see): off by default.
        {Tab::Movement, L"turn_mode.txt", Kind::Choice, L"Turning", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &TurnChoices()},
        {Tab::Movement, L"snap_fade.txt", Kind::On, L"Snap fade", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"comfort_vignette.txt", Kind::Choice, L"Vignette", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &VignetteChoices()},
        // The owner (2026-12-07): the game's "entered combat" smear, made quick for VR. On by
        // default (no file); not headset-tested yet (docs/COMBAT-ENTRY-FX.md). Its numbers are
        // in combat_fx.txt, a development switch.
        // The owner (2026-12-16): "an FPS-style blur around your peripheral" for being seen,
        // targeted or hit, and from which side (docs/HUD-PERIPHERAL-CUES.md). Shipped by the mod;
        // its words (each kind alone, the strength, the ring) are in peripheral_cues.txt; not
        // headset-tested yet.
        {Tab::Movement, L"peripheral_cues.txt", Kind::On, L"Edge cues: a soft glow at the view's edge toward an enemy noticing you (white to yellow as they notice), a red-orange pulse toward an attack or an arrow coming at you, blood from the side a hit came from, and a slow red beat at low health", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_combat_fx.txt", Kind::Off, L"A fight's start: a quick dark-red pulse at the view's edges (0.3 s, the middle clear)", 0, {}, {}, {}, Rule::None, false, false},
        // Picture
        {Tab::Picture, L"stereo_on.txt", Kind::On, L"Stereo in matched pairs (needs twice the headset's rate)", 0, {}, {}, {}, Rule::None, false, true},
        // Native stereo (docs/NATIVE-STEREO.md): no silent fall-back (the owner, 2026-12-09).
        {Tab::Picture, L"native_stereo.txt", Kind::Choice, L"\U0001F9EA Experimental: native stereo, both eyes in each frame (the VR anti-aliasing's Automatic gives it the game's FSR per eye; SMAA or SMAA T2x stay selectable; DLSS and XeSS are coming). The Graphics page's Native stereo pick writes it", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &NativeStereoChoices()},
        // fsr_framegen.txt (render/FsrFrameGen.h, docs/UPSCALE.md "FSR frame generation per eye"):
        // opt-in, not headset-tested; the owner's ask of 2026-12-14. Needs FSR per eye.
        {Tab::Picture, L"fsr_framegen.txt", Kind::On, L"\U0001F9EA Experimental: the mod's own FSR frame generation per eye, a made frame between the game's eye pairs from its own motion vectors (needs FSR per eye under native stereo; adds a little latency; the headset's rate is never lowered). Waits while the game's own frame generation runs per eye (game_fg.txt)", 0, {}, {}, {}, Rule::None, false, false},
        // game_fg.txt (render/GameFrameGen.h, docs/UPSCALE.md "The game's frame generation per eye"):
        // game-fg, shipped present; not headset-tested yet.
        {Tab::Picture, L"game_fg.txt", Kind::On, L"\U0001F9EA Experimental: the game's own frame generation (Frame Generation in its Graphics menu, or the launcher's VR Frame gen box) per eye in VR: each eye's made frame between its own images (needs native stereo and FSR per eye; the headset's rate is never lowered). Without the file it is held in passthrough in VR. Words: debug=1 (AMD's tear lines), debug_view=1, shadow_hold=0 (the made frames as AMD makes them: your shadow may go back and forth), shadow_hold=foot (on foot only, not in the saddle), body_hold=0 (your body and the horse in the made frames as AMD makes them), far_hold=0 (the distance in the made frames as AMD makes it), overlay_hold=0 (the highlights, markers and effects drawn where the newer real image has them: half a step ahead on made frames)", 0, {}, {}, {}, Rule::None, false, false},
        // ui_window.txt (render/UiCapture.h captures, xr/UiWindow.h shows; docs/VR-UI-WINDOW.md; the UI
        // swarm, 2026-12-14): opt-in, not headset-tested. One file for both halves.
        {Tab::Picture, L"ui_window.txt", Kind::On, L"\U0001F9EA Experimental: the game's UI alone on a VR window of its own (menus on the floating screen's curve in front of you, the HUD a band low in view), exact edges; words in the file: scale=1|2, menus=window|screen, stub, hud_width, hud_drop (read at start for the capture)", 0, {}, {}, {}, Rule::None, false, false},
        // The floating UI (docs/FLOATING-UI.md) is on by default, as every gameplay feature; it
        // shows the HUD in play too, so hud.txt now only matters with it off (and holds numbers).
        {Tab::Picture, L"no_floating_ui.txt", Kind::Off, L"Menus, map and cutscenes on a big floating screen; the HUD floats in front of you", 0, {}, {}, {}, Rule::None, false, false},
        // The loading circle over the mod's own black (xr/FadeSpinner.h, 2026-12-14): shown by default.
        {Tab::Picture, L"no_fade_spinner.txt", Kind::Off, L"A loading circle turns over the mod's black waits (the spirit start, the boot), so a long black never looks frozen", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Picture, L"no_hud_split.txt", Kind::Off, L"The HUD shows only its own pixels (copied before the game's UI pass)", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Picture, L"no_clean_world.txt", Kind::Off, L"The world in your eyes without the game's HUD, subtitles and cutscene bars (they float on the HUD)", 0, {}, {}, {}, Rule::None, true, false},
        // Not headset-tested yet (2026-12-11): on with no file, the owner decides the default.
        {Tab::Picture, L"game_hud.txt", Kind::Choice, L"The game's HUD in the headset (menus, map, cutscenes and the mod's own banners always show; the flat window keeps it; words: top_band_down <share> for the area's name, 0.22 lower with no word, top_right_in <factor> for the pick-ups, 3 times nearer the middle with no word)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &GameHudChoices()},
        {Tab::Picture, L"hud_hide.txt", Kind::Choice, L"The game's pop-ups: the stance and tool wheels, the stance symbol, the tool icons and the hit marker (words: screen names, none, hold_rt, hold_rb)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &HudHideChoices()},
        {Tab::Picture, L"hud_style.txt", Kind::Choice, L"The game's HUD Style and arrow warnings as its scripts see them (your save is not changed; a change may wait for a load)", 0, {}, {}, {}, Rule::None, true, false, nullptr, false, &HudStyleChoices()},
        {Tab::Picture, L"flat_ui.txt", Kind::Choice, L"The game's flat screen in the headset while it waits for you (cards, tutorial prompts, confirm boxes)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &FlatUiChoices()},
        // vr_ui.txt (xr/VrUi.h, docs/VR-UI-REWORK.md; the owner, 2026-12-15: "UI rework to make it
        // good in VR"): shipped present (core/ShippedDefaults.h).
        {Tab::Picture, L"vr_ui.txt", Kind::On, L"The VR UI rework: the HUD and the mod's banners stay still in the world while you look around (they follow the body, not the head), the HUD on one flat quad sized from the headset (every edge within 35 degrees), a dashboard under the horizon that holds still in a fight, the banners 1.6 m away as ink-wash notices with a seal, a title and a brush rule, sliding and fading in, and the VR menus in the same ink look; a sharper HUD (the game's own size, with mipmaps); the controls guide 1.1 m away; the in-game menu glides round; the subtitles on their own, 15 degrees under the horizon; the game's prompt line on the HUD; words: follow body|head, hud_turn, hud_settle, hud_fight_turn, hud_size, hud_up, banner_distance, banner_scale, banner_turn, style ink|shared|old, hud_texture sharp|old, guide_distance, menu_glide, subtitles own|row, subtitle_pitch, subtitle_turn, prompts game|vr, hud_layout single|parts, hud_distance, hud_width_deg, hud_height_deg, hud_tilt, hud_src, hud_compose auto|whole, hud_gaps, hud_linger, hud_head_follow, hud_head_follow_fight, hud_head_max", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Picture, L"hud.txt", Kind::On, L"The HUD in front of you even with the floating UI off (numbers in the file)", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Picture, L"no_view_fill.txt", Kind::Off, L"Fill the headset's view", 0, {}, {}, {}, Rule::None, false, false},
        // On by default, as every gameplay feature; a cutscene it cannot do stays on the screen.
        {Tab::Picture, L"no_cutscene_pov.txt", Kind::Off, L"Cutscenes through the samurai's eyes when the samurai is in them (else on the screen)", 0, {}, {}, {}, Rule::None, false, false},
        // On by default too (0.5): the player's share of Jin's arms while the scene leaves them calm.
        {Tab::Picture, L"cutscene_arms.txt", Kind::Numbers, L"Your arms in cutscenes through the samurai's eyes (share of its calm arms, 0 is off)", 1, {0.5f}, {0.0f}, {1.0f}, Rule::None, false, false},
        {Tab::Picture, L"shadow_distance.txt", Kind::Numbers, L"Sun shadow distance (times the game's own)", 1, {2.0f}, {0.5f}, {4.0f}, Rule::None, false, false},
        {Tab::Picture, L"grass_detail.txt", Kind::Numbers, L"Detailed grass distance (times the game's own)", 1, {4.0f}, {1.0f}, {4.0f}, Rule::None, false, false},
        {Tab::Picture, L"upscale.txt", Kind::Choice, L"Sharpness: each eye's image sharpened (RCAS), or the game's FSR / FSR 4 checked in the log", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &UpscaleChoices()},
        // EXPERIMENTAL (the owner, 2026-12-09): the game's size in the headset's shape.
        // Developers (the Mod page): the VR anti-aliasing over the automatic choice (VrAaChoices).
        {Tab::Picture, L"vr_aa.txt", Kind::Choice, L"VR anti-aliasing and upscaler over the automatic choice (FSR, DLSS, XeSS or SMAA)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &VrAaChoices()},
        {Tab::Picture, L"resolution.txt", Kind::Choice, L"EXPERIMENTAL: the game drawn in the headset eye's shape, not 16:9 (the game runs in Window); the Graphics page's experimental Headset and Scale write it (Auto: eye or eye <pct>; a headset: size <w> <h>)", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &ResolutionChoices()},
        {Tab::Picture, L"foliage.txt", Kind::Choice, L"Grass and flower distances in the headset", 0, {}, {}, {}, Rule::None, false, false, nullptr, false, &FoliageChoices()},
        // On in the tested settings (docs/STEADY-RENDER.md); not headset-tested yet. Its text:
        // the shadow and grass caps in big story battles. no_steady_render.txt turns it off.
        {Tab::Picture, L"steady_render.txt", Kind::On, L"Steady performance: gameplay graphics in the samurai's eyes during cutscenes", 0, {}, {}, {}, Rule::None, false, true, "1 3\n"},
    };
    for (const DebugSwitch& d : DebugSwitches()) {
        list.push_back({Tab::Debug, d.file, Kind::On, d.what, 0, {}, {}, {}, Rule::None, false, false});
    }
    return list;
    }();
    return all;
}

// What a setting is set to. For On and Off, `on` is what the player sees ticked. For a
// Choice, `choice` is its index, or -1 when the file holds something else (`own`, kept as it
// is: a player's "snap 40").
struct Value {
    bool on = false;
    float numbers[2] = {};
    int choice = 0;
    std::string own;
};

// A file's text as a Choice compares it: lower case, one space between words, none at the ends.
inline std::string ChoiceKey(const std::string& text) {
    std::string key;
    bool space = false;
    for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            space = !key.empty();
            continue;
        }
        if (space) key += ' ';
        space = false;
        key += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return key;
}

// The launcher's default: the settings that were tested for the release, so that every
// player starts the same. An Off file is for something that is on without it; a `tested`
// On switch is on too (it needs its file). This is also what a release zip ships.
inline Value Default(const Setting& s) {
    Value v;
    v.on = s.kind == Kind::Off || s.tested;
    v.numbers[0] = s.def[0];
    v.numbers[1] = s.def[1];
    return v;
}

// From whether the file is there, and what it holds. Numbers that are missing or out of
// range are the defaults, as the mod does.
inline Value FromFile(const Setting& s, bool exists, const std::string& text) {
    Value v = Default(s);
    if (s.kind == Kind::On) {
        v.on = exists;
    } else if (s.kind == Kind::Off) {
        v.on = !exists;
    } else if (s.kind == Kind::Choice) {
        if (exists && s.choices) {
            v.choice = -1;
            v.own = text;
            for (size_t i = 1; i < s.choices->size(); ++i) {
                if (ChoiceKey((*s.choices)[i].text) == ChoiceKey(text)) {
                    v.choice = static_cast<int>(i);
                    v.own.clear();
                }
            }
        }
    } else if (exists) {
        std::istringstream in(text);
        for (int i = 0; i < s.count; ++i) {
            float n = 0.0f;
            if (!(in >> n) || !std::isfinite(n) || n < s.low[i] || n > s.high[i]) {
                break;
            }
            v.numbers[i] = n;
        }
    }
    return v;
}

// Whether the file should be there for this value, and what to write in it.
inline bool FileWanted(const Setting& s, const Value& v) {
    if (s.kind == Kind::On) {
        return v.on;
    }
    if (s.kind == Kind::Off) {
        return !v.on;
    }
    if (s.kind == Kind::Choice) {
        return v.choice != 0;  // the first is no file; -1 keeps the player's own
    }
    for (int i = 0; i < s.count; ++i) {
        if (v.numbers[i] != s.def[i]) {
            return true;
        }
    }
    return false;  // the defaults need no file
}

inline std::string FileText(const Setting& s, const Value& v) {
    if (s.kind == Kind::Choice) {
        if (v.choice < 0) return v.own;
        if (!s.choices || v.choice >= static_cast<int>(s.choices->size())) return {};
        const char* text = (*s.choices)[static_cast<size_t>(v.choice)].text;
        return text ? text : std::string();
    }
    if (s.kind != Kind::Numbers) {
        return s.kind == Kind::On && s.content ? s.content : std::string();
    }
    std::string text;
    char number[32];
    for (int i = 0; i < s.count; ++i) {
        std::snprintf(number, sizeof(number), "%s%g", i ? " " : "", v.numbers[i]);
        text += number;
    }
    return text + "\n";
}

// The launcher's "Calibrate my body": the mod waits for the T-pose, measures, and removes it.
inline constexpr const wchar_t* kCalibrateFile = L"calibrate_now.txt";

// --- The mod's switch files: described here, never written (2026-12-10) -------------------
//
// The owner (2026-12-10): "The launcher should not have any access to any of the mod settings."
// That day an installed launcher of 2026-12-06 wrote its tested "16 8 4" over more_enemies.txt at
// every Play, taking the `person 0` line away three starts running. Since then Save, Play,
// installs and updates never write, remove or rename a mod switch file: the mod writes its own
// defaults once (core/ShippedDefaults.h), and the player edits the .txt files
// (docs/MOD-SETTINGS.md). The launcher's Developer box shows them, read only.

// A file name (no folder) as lower case ASCII, for comparing names.
inline std::wstring LowerName(const std::wstring& name) {
    std::wstring out = name;
    for (wchar_t& c : out) c = static_cast<wchar_t>(c >= L'A' && c <= L'Z' ? c - L'A' + L'a' : c);
    return out;
}

// The name after the last slash.
inline std::wstring FileNameOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// Whether `name` is one of the mod's switch files, or one set aside as <name>.off: a setting
// (Settings()), a default the mod ships (shipped::All()), or a development switch (DevSwitches()).
inline bool IsModSwitch(const std::wstring& name) {
    std::wstring n = LowerName(FileNameOf(name));
    if (n.size() > 4 && n.compare(n.size() - 4, 4, L".off") == 0) n.resize(n.size() - 4);
    for (const Setting& s : Settings()) {
        if (n == LowerName(s.file)) return true;
    }
    for (const shipped::Default& d : shipped::All()) {
        if (n == LowerName(d.file)) return true;
    }
    for (const wchar_t* dev : DevSwitches()) {
        if (n == LowerName(dev)) return true;
    }
    return false;
}

// One file the launcher may write in the game folder, and why.
struct LauncherFile {
    const wchar_t* file;
    const char* why;
};

// Everything the launcher writes in the game folder, apart from the mod's own binaries at an
// install or update. None of them is a mod setting: they are the launcher's own choices, or
// commands and records that the mod takes away or only reads once.
inline const std::vector<LauncherFile>& LauncherFiles() {
    static const std::vector<LauncherFile> all = {
        {shipped::kLauncherFile, "the launcher's own settings: graphics profiles, Skip launcher, Auto update, Developer"},
        {L"flat_mode.txt", "Play flat or Play in VR: how the launcher starts the game (core/ModSwitches.h)"},
        {L"xr_runtime.txt", "the headset software picked on the Graphics page (core/ModSwitches.h)"},
        {L"launcher_run.txt", "safe mode's switches off for one start; the mod reads it and takes it away (core/RunOverride.h)"},
        {L"safe_mode.txt", "this start is in safe mode; removed when the launcher opens again (core/LaunchProgress.h)"},
        {kCalibrateFile, "Calibrate (Help): a command, the T-pose panel once more; the mod takes it away"},
        {syncstereo::kFailedFile, "native stereo's failure seen (a record the mod writes; the launcher marks it seen)"},
    };
    return all;
}

// The mod settings the launcher writes, and only when the player changes them: on the Graphics
// page (the owner, 2026-12-12: "Add launcher options to change headsets and resolutions ... just
// mark them as experimental"): resolution.txt, from the experimental Headset and Scale
// (HeadsetPresets.h); and on the Controls page, thumb_rest.txt from the Thumb rest pick
// (ThumbRestChoices, 2026-12-12: lets a Quest player try the no-thumb-rest way). Never at Play or
// at a start; Auto at 100%, and Auto, take the file away.
inline const std::vector<LauncherFile>& PlayerPickFiles() {
    static const std::vector<LauncherFile> all = {
        {L"resolution.txt", "the Graphics page's experimental Headset and Scale, when the player changes them"},
        {L"thumb_rest.txt", "the Controls page's Thumb rest pick (Auto, Yes or No), when the player changes it"},
        {L"native_stereo.txt", "the Graphics page's experimental Native stereo pick (Off, On, or On with alternating eyes if it fails), when the player changes it"},
        // game-fg: the VR Frame gen box is the game's own FrameGen now (a game setting, not a mod
        // file), so fsr_framegen.txt is no longer written by the launcher. FSR is the recommended VR
        // upscaling pick (Graphics page).
        {L"vr_aa.txt", "the Graphics page's VR upscaling pick (Automatic, FSR, SMAA, DLSS, DLAA, XeSS), when the player changes it"},
        // 2026-12-18: the Blood pick under Play (Normal, Max, None), its level word only.
        {L"blood.txt", "the Blood pick under Play (Normal, Max or None), when the player changes it; the file's other words kept"},
    };
    return all;
}

// Whether the launcher may write or remove a file of this name: its own (LauncherFiles, two of
// them commands and records the development list names too), the player's picks
// (PlayerPickFiles), and never another mod switch file.
inline bool LauncherMayWrite(const std::wstring& path) {
    const std::wstring name = LowerName(FileNameOf(path));
    for (const LauncherFile& f : LauncherFiles()) {
        if (name == LowerName(f.file)) return true;
    }
    for (const LauncherFile& f : PlayerPickFiles()) {
        if (name == LowerName(f.file)) return true;
    }
    return !IsModSwitch(name);
}

// What the developer's list says a switch is now, from its file.
inline std::wstring SwitchState(const Setting& s, bool exists, const std::string& text) {
    if (s.kind == Kind::On) return exists ? L"on" : L"off";
    if (s.kind == Kind::Off) return exists ? L"off" : L"on";
    if (!exists) return L"default";
    std::wstring words;
    for (const char c : ChoiceKey(text)) {
        if (words.size() >= 40) {
            words += L"...";
            break;
        }
        words += static_cast<wchar_t>(static_cast<unsigned char>(c));
    }
    return words.empty() ? std::wstring(L"set (empty)") : L"set: " + words;
}

// A UTF-8 copy of a label (the labels are in the Basic Multilingual Plane).
inline std::string Utf8Of(const wchar_t* text) {
    std::string out;
    for (const wchar_t* p = text; p && *p; ++p) {
        unsigned c = static_cast<unsigned>(*p);
        // A surrogate pair (an emoji such as the test tube, U+1F9EA): one four-byte character.
        if (c >= 0xD800 && c < 0xDC00 && p[1] >= 0xDC00 && p[1] < 0xE000) {
            c = 0x10000 + ((c - 0xD800) << 10) + (static_cast<unsigned>(p[1]) - 0xDC00);
            ++p;
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
            continue;
        }
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// The text a shipped default writes, or nullptr when the mod ships no such file.
inline const char* ShippedText(const wchar_t* file) {
    for (const shipped::Default& d : shipped::All()) {
        if (LowerName(d.file) == LowerName(file)) return d.text;
    }
    return nullptr;
}

// A file's text as one line of a Markdown table cell.
inline std::string CellText(const std::string& text) {
    std::string out;
    for (const char c : text) {
        if (c == '\r') continue;
        if (c == '\n') {
            out += "; ";
        } else if (c == '|') {
            out += "\\|";
        } else if (c == '`') {
            out += '\'';
        } else {
            out += c;
        }
    }
    while (out.size() >= 2 && out.compare(out.size() - 2, 2, "; ") == 0) out.resize(out.size() - 2);
    return out;
}

// docs/MOD-SETTINGS.md, from the table above (launcher_selftest --write-mod-settings <file>
// writes it; the selftest checks the committed one is this text).
inline std::string ModSettingsDoc() {
    std::string doc =
        "# Mod settings\n\n"
        "<!-- Generated from src/launcher/LauncherCore.h Settings() by\n"
        "     build/bin/launcher_selftest.exe --write-mod-settings docs/MOD-SETTINGS.md\n"
        "     (launcher_selftest fails while this file is out of date). Do not edit by hand. -->\n\n"
        "The mod's settings are small text files in the game folder, next to `GhostOfTsushima.exe`\n"
        "(for Steam, usually `C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S CUT`).\n"
        "The mod owns them. The launcher (`TsushimaVR.exe`) never writes, removes or rewrites one;\n"
        "its Developer box (on Help) lists them, read only, with buttons that open the folder or a file.\n\n"
        "## How to change one\n\n"
        "- **On/off switch** (kind `on`): the file being there turns it on, whatever it holds. Create an\n"
        "  empty `<name>.txt` to turn it on; delete it (or rename it to `<name>.txt.off`) to turn it off.\n"
        "- **Off switch** (kind `off`, the `no_...` files): the feature is on without the file; the file turns it off.\n"
        "- **Numbers** (kind `numbers`): the file holds one or two numbers; no file is the default.\n"
        "- **Choice** (kind `choice`): the file holds one of the lines listed; no file is the first choice.\n"
        "  Many files also take more words; their docs say which.\n\n"
        "Save the file and the mod picks it up: most are read again while you play; a few only when the\n"
        "game starts, so restart the game if a change does not show. A file the mod does not understand\n"
        "is the default, and the log (`tsushimavr.log`) says what it read.\n\n"
        "## Defaults\n\n"
        "The mod writes its shipped defaults (`src/core/ShippedDefaults.h`) once, the first time it meets\n"
        "the folder or the switch, and lists them in `tsushimavr_shipped.txt`. A file you change or delete\n"
        "stays as you left it. The **Shipped** column below gives the text the mod writes; `-` means it\n"
        "ships no file (the default is the feature's own).\n\n"
        "After an update, a file that is still exactly an older version's shipped text is replaced by\n"
        "today's; one with only your values changed keeps them and gets today's new words at its end.\n"
        "The old file is kept as `<name>.bak-<date>`, the log says so in one line, and\n"
        "`tsushimavr_migrated.txt` records it. Any other text, a `.off` file and `save.txt` are left alone\n"
        "(`src/core/SwitchMigrate.h`).\n\n"
        "To undo every change: uninstall from the launcher (Help) and install again; the uninstaller\n"
        "removes all of these files.\n";
    for (int t = 0; t < static_cast<int>(Tab::Count); ++t) {
        const Tab tab = static_cast<Tab>(t);
        doc += std::string("\n## ") + Utf8Of(TabName(tab)) + "\n\n";
        doc += "| File | Kind | What it does | Shipped |\n|---|---|---|---|\n";
        for (const Setting& s : Settings()) {
            if (s.tab != tab) continue;
            const char* kind = s.kind == Kind::On ? "on" : s.kind == Kind::Off ? "off" : s.kind == Kind::Numbers ? "numbers" : "choice";
            std::string what = CellText(Utf8Of(s.label));
            if (s.kind == Kind::Numbers) {
                char range[96];
                if (s.count == 1) {
                    std::snprintf(range, sizeof(range), " (%g to %g; default %g)", s.low[0], s.high[0], s.def[0]);
                } else {
                    std::snprintf(range, sizeof(range), " (%g to %g, %g to %g; default %g %g)", s.low[0], s.high[0],
                                  s.low[1], s.high[1], s.def[0], s.def[1]);
                }
                what += range;
            }
            if (s.kind == Kind::Choice && s.choices) {
                what += ". No file: " + CellText(Utf8Of((*s.choices)[0].label));
                for (size_t i = 1; i < s.choices->size(); ++i) {
                    const Choice& c = (*s.choices)[i];
                    what += "; `" + CellText(c.text ? c.text : "") + "`: " + CellText(Utf8Of(c.label));
                }
            }
            const char* shipped = ShippedText(s.file);
            const std::string ship = !shipped ? std::string("-")
                                     : CellText(shipped).empty() ? std::string("empty file")
                                                                 : "`" + CellText(shipped) + "`";
            doc += "| `" + Utf8Of(s.file) + "` | " + kind + " | " + what + " | " + ship + " |\n";
        }
    }
    doc += "\n## Shipped by the mod, not in the tables above\n\n| File | Shipped |\n|---|---|\n";
    for (const shipped::Default& d : shipped::All()) {
        bool listed = false;
        for (const Setting& s : Settings()) listed = listed || LowerName(s.file) == LowerName(d.file);
        if (listed) continue;
        const std::string text = CellText(d.text);
        doc += "| `" + Utf8Of(d.file) + "` | " + (text.empty() ? std::string("empty file") : "`" + text + "`") + " |\n";
    }
    doc += "\n## The launcher's own files\n\n"
           "The only files the launcher writes in the game folder (besides the mod's binaries when it\n"
           "installs or updates). None of them is a mod setting. One exception, by your own action: when\n"
           "you hold the T-pose in the headset before the game starts (docs/AUTO-CALIBRATION.md), that\n"
           "calibration writes your body's measurements (`camera_*.txt`, `reach.txt` and the like) the same\n"
           "way the mod's calibration in the game does.\n\n| File | Why |\n|---|---|\n";
    for (const LauncherFile& f : LauncherFiles()) {
        doc += "| `" + Utf8Of(f.file) + "` | " + CellText(f.why) + " |\n";
    }
    return doc;
}

// Checks typed numbers. Empty if they are fine, or what is wrong.
inline std::wstring Problem(const Setting& s, const float numbers[2]) {
    wchar_t text[200];
    for (int i = 0; i < s.count; ++i) {
        if (!std::isfinite(numbers[i]) || numbers[i] < s.low[i] || numbers[i] > s.high[i]) {
            std::swprintf(text, 200, L"%ls: %g to %g", s.label, s.low[i], s.high[i]);
            return text;
        }
    }
    if (s.rule == Rule::Curve && numbers[0] != 0.0f && std::fabs(numbers[0]) < 150.0f) {
        std::swprintf(text, 200, L"%ls: the radius is 0 (straight), or at least 150 either way",
                      s.label);
        return text;
    }
    if (s.rule == Rule::Apart5 && !(numbers[1] >= numbers[0] + 5.0f)) {
        std::swprintf(text, 200, L"%ls: the second is at least 5 more than the first", s.label);
        return text;
    }
    return {};
}

// --- Steam ---------------------------------------------------------------------------

inline constexpr const wchar_t* kAppId = L"2215430";
inline constexpr const wchar_t* kGameExe = L"GhostOfTsushima.exe";

// The values of every `"key" "value"` line with this key, in a Steam .vdf or .acf file.
// Steam writes a backslash as two.
inline std::vector<std::string> VdfValues(const std::string& text, const std::string& key) {
    std::vector<std::string> values;
    const std::string quoted = "\"" + key + "\"";
    size_t at = 0;
    while ((at = text.find(quoted, at)) != std::string::npos) {
        size_t open = text.find_first_not_of(" \t", at + quoted.size());
        at += quoted.size();
        if (open == std::string::npos || text[open] != '"') {
            continue;  // a section, not a value
        }
        std::string value;
        size_t i = open + 1;
        for (; i < text.size() && text[i] != '"' && text[i] != '\n'; ++i) {
            if (text[i] == '\\' && i + 1 < text.size()) {
                ++i;
            }
            value += text[i];
        }
        if (i < text.size() && text[i] == '"') {
            values.push_back(value);
        }
        at = i;
    }
    return values;
}

// --- OpenXR runtimes -------------------------------------------------------------------

inline std::wstring Lower(std::wstring s) {
    for (wchar_t& c : s) {
        c = static_cast<wchar_t>(c >= L'A' && c <= L'Z' ? c - L'A' + L'a' : c);
    }
    return s;
}

// A name for a runtime's manifest path that a player knows.
inline std::wstring RuntimeName(const std::wstring& path) {
    const std::wstring p = Lower(path);
    const auto has = [&](const wchar_t* part) { return p.find(part) != std::wstring::npos; };
    if (has(L"virtualdesktop") || has(L"virtual desktop")) return L"Virtual Desktop";
    if (has(L"steamvr") || has(L"steamxr")) return L"SteamVR";
    if (has(L"oculus") || has(L"meta")) return L"Meta Quest Link";
    if (has(L"mixedreality")) return L"Windows Mixed Reality";
    if (has(L"pico")) return L"Pico Connect";
    if (has(L"pimax")) return L"Pimax";
    if (has(L"varjo")) return L"Varjo";
    if (has(L"vive")) return L"VIVE";
    if (has(L"alvr")) return L"ALVR";
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// --- The version under the name ---------------------------------------------------------
//
// "Beta 0.3.6 · build 4f29bcb" ("Alpha 0.1.0 RC1 · ..." before 0.3): the release in the game folder (its tag and commit), or
// else this launcher's own (the version and commit it was built with). The owner, bout 135:
// "give a version number so users know exactly what build they're on".
inline std::wstring VersionLine(const std::string& tag, const std::string& commit, const std::string& builtVersion) {
    std::string t = tag;
    if (!t.empty() && (t[0] == 'v' || t[0] == 'V')) t.erase(0, 1);
    std::string number, pre;
    const size_t dash = t.find('-');
    number = t.substr(0, dash);
    if (dash != std::string::npos) pre = t.substr(dash + 1);
    const bool numberOk = !number.empty() && std::all_of(number.begin(), number.end(), [](char c) {
        return (c >= '0' && c <= '9') || c == '.';
    });
    if (!numberOk) {
        number = builtVersion;
        pre.clear();
    }
    std::string lower;
    for (char c : pre) lower += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    // Beta from 0.3 on (the pre-beta v0.3.0 "Shura" and the beta of 2026-12-18; their tags say no
    // "beta": v0.3.6 read "Alpha 0.3.6"), or when the tag says so.
    unsigned major = 0, minor = 0;
    {
        size_t i = 0;
        while (i < number.size() && number[i] >= '0' && number[i] <= '9') major = major * 10 + (number[i++] - '0');
        if (i < number.size() && number[i] == '.') ++i;
        while (i < number.size() && number[i] >= '0' && number[i] <= '9') minor = minor * 10 + (number[i++] - '0');
    }
    const bool beta = lower.find("beta") != std::string::npos || major > 0 || minor >= 3;
    std::wstring stage = beta ? L"Beta" : L"Alpha";
    std::wstring line = stage + L" " + std::wstring(number.begin(), number.end());
    const size_t rc = lower.find("rc");
    if (rc != std::string::npos) {
        std::string n;
        for (size_t i = rc + 2; i < lower.size() && lower[i] >= '0' && lower[i] <= '9'; ++i) n += lower[i];
        line += L" RC" + std::wstring(n.begin(), n.end());
    }
    const std::string shortCommit = commit.substr(0, 7);
    line += L"  ·  build " + (shortCommit.empty() ? std::wstring(L"dev") : std::wstring(shortCommit.begin(), shortCommit.end()));
    return line;
}

// --- The Headset list on the home screen ------------------------------------------------
//
// Plain names only (the owner, bout 135: no "Windows default", no paths): the runtimes the
// mod supports today (docs/INSTALL.md: Virtual Desktop, tested; SteamVR; Meta Quest Link),
// one entry each, and Windows' active one by name even when it is another. Paths are only in
// the report and the log.

struct HeadsetEntry {
    std::wstring name;
    std::wstring path;  // the runtime's manifest
};

inline const std::vector<const wchar_t*>& SupportedRuntimes() {
    static const std::vector<const wchar_t*> names = {L"Virtual Desktop", L"SteamVR", L"Meta Quest Link"};
    return names;
}

inline bool SamePath(const std::wstring& a, const std::wstring& b) { return !a.empty() && Lower(a) == Lower(b); }

inline std::vector<HeadsetEntry> HeadsetList(const std::vector<std::wstring>& paths, const std::wstring& active) {
    std::vector<HeadsetEntry> list;
    for (const wchar_t* supported : SupportedRuntimes()) {
        HeadsetEntry entry;
        for (const std::wstring& path : paths) {
            if (RuntimeName(path) != supported) continue;
            // Windows' active one when two have the same name.
            if (entry.path.empty() || SamePath(path, active)) entry = {supported, path};
        }
        if (!entry.path.empty()) list.push_back(entry);
    }
    bool listed = active.empty();
    for (const HeadsetEntry& e : list) listed = listed || SamePath(e.path, active);
    if (!listed) list.push_back({RuntimeName(active), active});
    return list;
}

// The entry to show: the player's choice (xr_runtime.txt), else Windows' active one. -1 when
// the list is empty.
inline int HeadsetPick(const std::vector<HeadsetEntry>& list, const std::wstring& chosen, const std::wstring& active) {
    for (const std::wstring& want : {chosen, active}) {
        for (size_t i = 0; i < list.size(); ++i) {
            if (SamePath(list[i].path, want)) return static_cast<int>(i);
        }
    }
    return list.empty() ? -1 : 0;
}

// What xr_runtime.txt should hold for the shown entry: empty for Windows' active one (the
// mod then follows Windows), else its path.
inline std::wstring HeadsetRuntime(const std::vector<HeadsetEntry>& list, int index, const std::wstring& active) {
    if (index < 0 || index >= static_cast<int>(list.size())) return {};
    const std::wstring& path = list[static_cast<size_t>(index)].path;
    return SamePath(path, active) ? std::wstring{} : path;
}

// --- The game's graphics settings ------------------------------------------------------

// The game's display mode. The launcher writes Window only (the owner, 2026-12-12: "We should
// stop setting it into borderless or full screen. Let's keep it in windowed mode so we can set it
// in the XR view"): the headset's size comes from resolution.txt (HeadsetPresets.h), which the mod
// gives the game's swapchain and render size whatever the window is, so the monitor never caps
// it. Borderless and Exclusive stay in the enum only to read old launcher files.
enum class Display { Borderless, Exclusive, Windowed };
inline constexpr const wchar_t* kDisplayLabel = L"Window (VR draws its own view)";
enum class Quality { Keep, VeryHigh, Lighter };  // Lighter: for stereo in matched pairs

struct Profile {
    bool own = false;  // the player's own settings, from before the launcher changed them
    Display display = Display::Windowed;  // always Window (above)
    uint32_t width = 2560, height = 1440;
    uint32_t upscaler = 0;  // UpscaleMethod: 0 off, 1 DLSS, 2 FSR, 3 XeSS
    uint32_t upscale = 3;   // UpscaleQuality, in the order of the game's list (see below)
    // SMAA, not temporal (the owner, 2026-12-04): the eyes alternate frames (AER), and temporal
    // AA or upscaling blends one eye into the other. Until native stereo, FSR 4 or DLSS.
    uint32_t aa = 1;        // AA: 0 off, 1 SMAA, 2 SMAA T2x, 3 TAA, 4 DLAA, 5 FSR, 6 XeAA
    Quality quality = Quality::VeryHigh;
    bool vsync = false;
    bool frameGen = false;
    bool lensOff = true;  // depth of field, motion blur, grain, vignette, flares
};

inline const wchar_t* const kUpscalers[] = {L"Off", L"DLSS", L"FSR", L"XeSS"};
// The game's own lists (the name tables in GhostOfTsushima.exe, ChooseVrAa's note; the last
// quality, Ultra Quality Plus, is not offered).
inline const wchar_t* const kUpscaleQualities[] = {L"Ultra Performance", L"Performance",
                                                   L"Balanced", L"Quality", L"Ultra Quality"};
inline const wchar_t* const kAntiAliasing[] = {L"Off", L"SMAA", L"SMAA T2x", L"TAA",
                                               L"DLAA", L"FSR native AA", L"XeAA"};

inline Profile VrProfile() { return Profile{}; }

inline Profile FlatProfile() {
    Profile p;
    p.own = true;
    return p;
}

// Whether a profile's picture blends frames: an upscaler, or a temporal AA (SMAA T2x and up).
inline bool TemporalProfile(const Profile& p) { return p.upscaler != 0 || p.aa >= 2; }

// --- The game's anti-aliasing and upscaler in VR, chosen by the stereo and the GPU -------------
//
// The owner, 2026-12-09: "Cut FSR 1, we'll use FSR 4", and "add DLSS and XeSS". The game has
// its own FSR (which AMD's driver upgrades to FSR 4 on a Radeon RX 9000), DLSS (NVIDIA RTX) and
// XeSS (Intel, any GPU). All three are temporal: one history, so they are right only when each
// eye keeps its own. The game keeps one history for both eyes, with alternating eyes
// (stereo_on.txt, AER) and with native stereo too (native_stereo.txt `on`: both eyes rendered
// each tick, one after the other through the same history; docs/NATIVE-STEREO.md B6): bout 244
// (2026-12-09), FSR native AA under native stereo doubled the picture. So stereo is SMAA and no
// upscaler until each eye has its own history (per eye: ChooseVrAa below). In mono (neither), the
// profile's own choice is kept. vr_aa.txt (Mod, Picture:
// developers only) overrides the choice. The game's values (GhostOfTsushima.exe v1053.9.1110,
// the name tables after "XeAA" at file offset 0x14993B8): AA 0 Off, 1 SMAA, 2 SMAAT2x, 3 TAA,
// 4 DLAA, 5 FSR, 6 XeAA; UpscaleMethod 0 None, 1 DLSS, 2 FSR, 3 XeSS; UpscaleQuality 0 Ultra
// Performance, 1 Performance, 2 Balanced, 3 Quality, 4 Ultra Quality, 5 Ultra Quality Plus.
// Docs: docs/UPSCALE.md, docs/HEADSET-RESOLUTION.md.

enum class VrAa { Keep, Smaa, Fsr, Dlss, Dlaa, Xess, FsrNative, XessNative };

// The main GPU, for the choice: the DXGI adapter's vendor id and its name.
enum class GpuKind { Other, Amd, NvidiaRtx, NvidiaOther, IntelArc, IntelOther };

inline GpuKind GpuKindOf(uint32_t vendorId, const std::wstring& name) {
    const auto has = [&](const wchar_t* word) { return name.find(word) != std::wstring::npos; };
    switch (vendorId) {
        case 0x1002:
        case 0x1022: return GpuKind::Amd;
        case 0x10DE: return has(L"RTX") ? GpuKind::NvidiaRtx : GpuKind::NvidiaOther;
        case 0x8086: return has(L"Arc") ? GpuKind::IntelArc : GpuKind::IntelOther;
        default: return GpuKind::Other;
    }
}

inline const wchar_t* GpuKindName(GpuKind gpu) {
    switch (gpu) {
        case GpuKind::Amd: return L"an AMD GPU";
        case GpuKind::NvidiaRtx: return L"an NVIDIA RTX GPU";
        case GpuKind::NvidiaOther: return L"an NVIDIA GPU without DLSS";
        case GpuKind::IntelArc: return L"an Intel Arc GPU";
        case GpuKind::IntelOther: return L"an Intel GPU";
        default: return L"this GPU";
    }
}

// native_stereo.txt's text asks for `on` (both eyes rendered each tick): a mode word alone on a
// line, or `sync on` / `sync=on`; the last mode word wins, '#' starts a comment. The same
// words as the mod's own reading (game/SyncStereo.h ParseSwitch).
inline bool NativeStereoOn(const std::string& text) {
    bool on = false;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) {
            c = c == '=' ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        std::istringstream words(line);
        std::string first, second, extra, fourth;
        words >> first >> second >> extra >> fourth;
        // `fallback` or `quit` may follow the mode word (`on fallback`, `sync on fallback`).
        const auto tail = [](const std::string& w) { return w == "fallback" || w == "quit"; };
        std::string mode;
        if (second.empty() || (tail(second) && extra.empty())) mode = first;
        else if (first == "sync" && (extra.empty() || (tail(extra) && fourth.empty()))) mode = second;
        if (mode == "on") on = true;
        else if (mode == "off" || mode == "probe") on = false;
    }
    return on;
}

inline int NativeStereoIndex(bool exists, const std::string& text) {
    if (!exists || !NativeStereoOn(text)) return 0;
    std::string lower = text;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return lower.find("fallback") != std::string::npos ? 2 : 1;
}

// vr_aa.txt's word: auto (or no file), smaa, fsr, fsr_native (FSR at native resolution as the AA, no upscaler), dlss, dlaa, xess. Keep stands for auto.
inline VrAa ParseVrAa(const std::string& text) {
    std::istringstream in(text);
    std::string word;
    in >> word;
    for (char& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (word == "smaa") return VrAa::Smaa;
    if (word == "fsr") return VrAa::Fsr;
    if (word == "dlss") return VrAa::Dlss;
    if (word == "dlaa") return VrAa::Dlaa;
    if (word == "xess") return VrAa::Xess;
    if (word == "fsr_native" || word == "fsrnative") return VrAa::FsrNative;
    if (word == "xess_native" || word == "xeaa") return VrAa::XessNative;
    return VrAa::Keep;
}

// The VR upscaling pick (Graphics page) for vr_aa.txt's text: VrAaChoices is in VrAa's order.
inline int VrAaIndex(bool exists, const std::string& text) {
    return exists ? static_cast<int>(ParseVrAa(text)) : 0;
}

struct VrAaPick {
    VrAa aa = VrAa::Keep;
    bool forced = false;  // vr_aa.txt chose it
};

// The choice. `native`: native_stereo.txt `on`; `pairs`: stereo_on.txt; `high`: the game
// already draws many pixels (resolution.txt `eye`, or a 4K profile; kept for the callers, the
// per-eye choice is the native-resolution AA on every card).
//
// Each eye with its own temporal history under native stereo, by the card (2026-12-16, the owner:
// "the launcher choosing by card"): AMD and any other card the game's FSR native AA with FSR per
// eye (headset-tested on an RX 9070 XT 2026-12-14, "looks great"); an NVIDIA RTX card DLAA with
// DLSS per eye (Streamline viewport 1 for the right eye); an Intel Arc card XeAA with XeSS per eye
// (a second XeSS context). DLSS and XeSS per eye are 🧪: no NVIDIA or Intel card in-house; each
// is switched here (kAutoDlssPerEye, kAutoXessPerEye), and when the mod wrote that it failed
// (`upscale: PER-EYE FAILED: xess|dlss` in the last log, PerEyeFailedInLog) the next start
// falls back to FSR per eye. vr_aa.txt (the Graphics page's VR upscaling) is over all of it.
// Alternate eyes are unchanged (SMAA).
inline constexpr bool kAutoDlssPerEye = false;  // owner 12-16: FSR until a tester confirms
inline constexpr bool kAutoXessPerEye = false;  // owner 12-16: FSR until a tester confirms

// Which upscaler keeps a history per eye for a choice (upscale.txt's first word).
enum class PerEyeKind { None, Fsr, Xess, Dlss };
inline PerEyeKind PerEyeKindOf(VrAa aa) {
    switch (aa) {
        case VrAa::Keep:  // Automatic leaves FSR unless the card says otherwise (ChooseVrAa)
        case VrAa::Fsr:
        case VrAa::FsrNative: return PerEyeKind::Fsr;
        case VrAa::Xess:
        case VrAa::XessNative: return PerEyeKind::Xess;
        case VrAa::Dlss:
        case VrAa::Dlaa: return PerEyeKind::Dlss;
        default: return PerEyeKind::None;
    }
}

// The per-eye paths that failed in the last run (the mod's markers, render/PerEyeUpscale.h).
struct PerEyeFailures {
    bool xess = false, dlss = false;
};
inline PerEyeFailures PerEyeFailedInLog(const std::string& log) {
    PerEyeFailures f;
    f.xess = log.find("upscale: PER-EYE FAILED: xess") != std::string::npos;
    f.dlss = log.find("upscale: PER-EYE FAILED: dlss") != std::string::npos;
    return f;
}

// upscale.txt asks for FSR per eye (`fsr per_eye ...`; render/Upscale.h Parse).
inline bool UpscalePerEye(const std::string& text) {
    const tsv::upscale::Settings s = tsv::upscale::Parse(text);
    return s.mode == tsv::upscale::Mode::Fsr && s.perEye;
}

// upscale.txt's per-eye upscaler (None when it has no `per_eye`).
inline PerEyeKind UpscalePerEyeKind(const std::string& text) {
    const tsv::upscale::Settings s = tsv::upscale::Parse(text);
    if (!s.perEye) return PerEyeKind::None;
    switch (s.mode) {
        case tsv::upscale::Mode::Fsr: return PerEyeKind::Fsr;
        case tsv::upscale::Mode::Xess: return PerEyeKind::Xess;
        case tsv::upscale::Mode::Dlss: return PerEyeKind::Dlss;
        default: return PerEyeKind::None;
    }
}

inline const char* PerEyeWord(PerEyeKind kind) {
    switch (kind) {
        case PerEyeKind::Fsr: return "fsr";
        case PerEyeKind::Xess: return "xess";
        case PerEyeKind::Dlss: return "dlss";
        default: return "";
    }
}

// upscale.txt's text for native stereo, at Play and at the native stereo and VR upscaling picks:
// with native stereo and an upscaler that has a history per eye (`kind`: the VR anti-aliasing's
// choice), `<kind> per_eye` with the player's sharpening (0.3 when the file had none; FSR's own
// game_sharpen kept for FSR); without native stereo, a `per_eye` goes back to the shipped
// `sharpen 0.6` (alternate eyes as before 2026-12-14). Empty: the file stays as it is.
inline constexpr float kNativeFsrSharpen = 0.3f;
inline std::string NativeUpscaleText(bool native, PerEyeKind kind, const std::string& current) {
    const tsv::upscale::Settings s = tsv::upscale::Parse(current);
    const PerEyeKind now = UpscalePerEyeKind(current);
    if (!native) return now != PerEyeKind::None ? std::string("sharpen 0.6\n") : std::string();
    if (kind == PerEyeKind::None || now == kind) return std::string();
    const bool upscaler = s.mode == tsv::upscale::Mode::Fsr || s.mode == tsv::upscale::Mode::Xess ||
                          s.mode == tsv::upscale::Mode::Dlss;
    const float sharpen = upscaler ? s.sharpen : kNativeFsrSharpen;
    char text[96];
    if (kind == PerEyeKind::Fsr && s.mode == tsv::upscale::Mode::Fsr && s.gameSharpen >= 0.0f) {
        std::snprintf(text, sizeof(text), "fsr per_eye sharpen %g game_sharpen %g\n", static_cast<double>(sharpen),
                      static_cast<double>(s.gameSharpen));
    } else {
        std::snprintf(text, sizeof(text), "%s per_eye sharpen %g\n", PerEyeWord(kind), static_cast<double>(sharpen));
    }
    return text;
}
// FSR (`fsr` true) or nothing, as before XeSS and DLSS per eye.
inline std::string NativeUpscaleText(bool native, bool fsr, const std::string& current) {
    return NativeUpscaleText(native, fsr ? PerEyeKind::Fsr : PerEyeKind::None, current);
}

inline VrAaPick ChooseVrAa(bool native, bool pairs, GpuKind gpu, bool high, VrAa forced = VrAa::Keep,
                           bool perEyeFsr = false, PerEyeFailures failed = {}) {
    if (forced != VrAa::Keep) return {forced, true};
    // `perEyeFsr` no longer changes the choice: the launcher writes upscale.txt with it
    // (NativeUpscaleText).
    (void)perEyeFsr;
    (void)high;
    if (native) {
        switch (gpu) {
            case GpuKind::NvidiaRtx:
                return {kAutoDlssPerEye && !failed.dlss ? VrAa::Dlaa : VrAa::FsrNative, false};
            case GpuKind::IntelArc:
                return {kAutoXessPerEye && !failed.xess ? VrAa::XessNative : VrAa::FsrNative, false};
            default: return {VrAa::FsrNative, false};  // AMD, and any other card: FSR runs anywhere
        }
    }
    return {pairs ? VrAa::Smaa : VrAa::Keep, false};
}

// Whether the VR Frame generation box can be used: the game's frame generation per eye (game-fg)
// needs native stereo and an FSR in the game (the VR upscaling's choice: FSR per eye routes the
// renders' eyes), as the mod's own gate (render/GameFrameGen.h Choose).
inline bool FsrFrameGenAvailable(bool native, VrAa chosen) {
    return native && (chosen == VrAa::Fsr || chosen == VrAa::FsrNative);
}

// Whether the game already draws many pixels: resolution.txt `eye`, or a profile of 2160 lines.
inline bool HighPixels(const std::string& resolutionText, uint32_t height) {
    return headsetres::Parse(resolutionText).mode == headsetres::Mode::Eye || height >= 2160;
}

inline const wchar_t* VrAaName(VrAa aa) {
    switch (aa) {
        case VrAa::Smaa: return L"SMAA, no upscaler";
        case VrAa::Fsr: return L"the game's FSR at Quality";
        case VrAa::Dlss: return L"the game's DLSS at Quality";
        case VrAa::Dlaa: return L"the game's DLAA";
        case VrAa::Xess: return L"the game's XeSS at Quality";
        case VrAa::FsrNative: return L"the game's FSR native AA, no upscaler";
        case VrAa::XessNative: return L"the game's XeAA (XeSS), no upscaler";
        default: return L"the profile's own";
    }
}

// The game's values for a choice, put over `values` (Keep changes nothing). SMAA keeps AA off
// when it was off.
inline void ApplyVrAa(VrAa aa, std::vector<std::pair<const wchar_t*, uint32_t>>* values) {
    if (aa == VrAa::Keep) return;
    const auto set = [&](const wchar_t* key, uint32_t value, bool keepOff) {
        for (auto& [name, v] : *values) {
            if (std::wcscmp(name, key) == 0) {
                if (!(keepOff && v == 0)) v = value;
                return;
            }
        }
        values->push_back({key, value});
    };
    switch (aa) {
        case VrAa::Smaa:
            set(L"UpscaleMethod", 0, false);
            set(L"AA", 1, true);
            break;
        case VrAa::Fsr:
            set(L"UpscaleMethod", 2, false);
            set(L"UpscaleQuality", 3, false);
            set(L"AA", 5, false);
            break;
        case VrAa::Dlss:
            set(L"UpscaleMethod", 1, false);
            set(L"UpscaleQuality", 3, false);
            set(L"AA", 4, false);
            break;
        case VrAa::Dlaa:
            set(L"UpscaleMethod", 0, false);
            set(L"AA", 4, false);
            break;
        case VrAa::FsrNative:
            set(L"UpscaleMethod", 0, false);
            set(L"AA", 5, false);
            break;
        case VrAa::Xess:
            set(L"UpscaleMethod", 3, false);
            set(L"UpscaleQuality", 3, false);
            set(L"AA", 6, false);
            break;
        case VrAa::XessNative:
            set(L"UpscaleMethod", 0, false);
            set(L"AA", 6, false);
            break;
        default:
            break;
    }
}

// The Graphics page's line: what VR uses and why. `perEyeFsr`: upscale.txt has `fsr per_eye`;
// `failed`: the per-eye paths the last run said failed (PerEyeFailedInLog).
inline std::wstring VrAaNote(const VrAaPick& pick, bool native, bool pairs, GpuKind gpu,
                             bool perEyeFsr = false, PerEyeFailures failed = {}) {
    std::wstring line = L"VR anti-aliasing: ";
    line += VrAaName(pick.aa);
    const PerEyeKind kind = PerEyeKindOf(pick.aa);
    if (native && (kind == PerEyeKind::Xess || kind == PerEyeKind::Dlss)) {
        // XeSS or DLSS per eye (🧪): upscale.txt follows at Play (NativeUpscaleText).
        line += pick.forced ? L" (VR upscaling pick)" : L", because native stereo is on and this is ";
        if (!pick.forced) line += GpuKindName(gpu);
        line += kind == PerEyeKind::Dlss
                    ? L": each eye its own DLSS history (Streamline viewport 1 for the right eye). \U0001F9EA untested on "
                      L"an NVIDIA card: if the log says it failed, the next start uses FSR per eye."
                    : L": each eye its own XeSS history (a second XeSS context). \U0001F9EA untested on an Intel card: "
                      L"if the log says it failed, the next start uses FSR per eye.";
        return line;
    }
    if (pick.forced && native && perEyeFsr) {
        // vr_aa.txt is over all: FSR per eye works only when it leaves the game an FSR.
        if (pick.aa == VrAa::Fsr || pick.aa == VrAa::FsrNative) {
            return line + L" (VR upscaling pick), each eye its own FSR history (Sharpness: FSR per eye).";
        }
        return line + L" (VR upscaling pick). Sharpness asks for FSR per eye, which needs FSR: set "
                      L"VR upscaling to Automatic or an FSR.";
    }
    if (pick.forced) return line + L" (VR upscaling pick).";
    if (native && (pick.aa == VrAa::Fsr || pick.aa == VrAa::FsrNative)) {
        line += perEyeFsr ? L", because native stereo is on: each eye its own FSR history (Sharpness: FSR per eye)"
                          : L", because native stereo is on: each eye gets its own FSR history (Sharpness is set to "
                            L"FSR per eye at Play)";
        if (gpu == GpuKind::Amd) line += L"; AMD's driver makes it FSR 4 on an RX 9000";
        if (gpu == GpuKind::NvidiaRtx && failed.dlss) line += L"; DLSS per eye failed in the last run (see the log)";
        if (gpu == GpuKind::IntelArc && failed.xess) line += L"; XeSS per eye failed in the last run (see the log)";
        return line + L".";
    }
    if (native) {
        return line + L", because native stereo is on (the game keeps one history for both eyes; a "
                      L"temporal one would double the picture).";
    }
    if (pairs) return line + L", because the eyes alternate (a temporal one would mix them).";
    return line + L" (mono).";
}

// --- The headset's preview (Graphics page; render/HeadsetResolution.h) -----------------------

// The headset list's names: the one found at the last start first (when there is one), then the
// table. `found`: the launcher read tsushimavr_headset.txt.
inline std::vector<std::wstring> HeadsetNames(const headsetres::Known& known) {
    std::vector<std::wstring> names;
    if (known.Valid()) {
        std::wstring system(known.system.begin(), known.system.end());
        wchar_t text[160];
        std::swprintf(text, 160, L"Found: %ls (%u x %u an eye)", system.empty() ? L"headset" : system.c_str(),
                      known.eyes[0].width, known.eyes[0].height);
        names.push_back(text);
    }
    for (const headsetres::Headset& h : headsetres::kHeadsets) {
        names.push_back(std::wstring(h.name, h.name + std::strlen(h.name)));
    }
    return names;
}

// What resolution.txt's text draws at for the picked entry (`pick` in HeadsetNames' order),
// with the game's own size gameW x gameH, in one or two short lines.
inline std::wstring HeadsetPreview(const headsetres::Known& known, int pick, const std::string& resolutionText,
                                   uint32_t gameW, uint32_t gameH) {
    using namespace headsetres;
    const bool found = known.Valid();
    Eye eye;
    Cover need;
    std::wstring what;
    wchar_t text[400];
    if (found && pick == 0) {
        eye = known.eyes[0];
        need = CoverOf(known.eyes[0], known.eyes[1]);
    } else {
        const int index = found ? pick - 1 : pick;
        if (index < 0 || index >= kHeadsetCount) return L"Start once with the headset to see its eye.";
        const Headset& h = kHeadsets[index];
        eye = TableEye(h);
        std::swprintf(text, 400, L"Panel %u x %u an eye; its runtime asks about %u x %u. ", h.panelW, h.panelH,
                      eye.width, eye.height);
        what = text;
    }
    const headsetres::Settings s = headsetres::Parse(resolutionText);
    const Coverage now = CoverageOf(gameW, gameH, eye, need);
    if (now.x > 0.0f) {
        std::swprintf(text, 400, L"%u x %u fills %.0f%% x %.0f%% of each eye's pixels. ", gameW, gameH,
                      now.x * 100.0f, now.y * 100.0f);
        what += text;
    }
    const Target t = TargetSize(s.mode == Mode::Off ? headsetres::Parse("match") : s, eye, need, gameW, gameH);
    if (!t.size.Valid()) return what;
    const Coverage then = CoverageOf(t.size.width, t.size.height, eye, need);
    const wchar_t* label = s.mode == Mode::Off ? L"Headset's shape (Picture tab) would draw" : L"Picture tab: draws";
    if (then.x > 0.0f) {
        std::swprintf(text, 400, L"%ls %u x %u: %.0f%% x %.0f%%.", label, t.size.width, t.size.height,
                      then.x * 100.0f, then.y * 100.0f);
    } else {
        std::swprintf(text, 400, L"%ls about %u x %u.", label, t.size.width, t.size.height);
    }
    return what + text;
}

// Every value that a profile can write, so that the player's own can be kept first.
inline const std::vector<const wchar_t*>& GraphicsKeys() {
    static const std::vector<const wchar_t*> keys = {
        L"Fullscreen", L"ExclusiveFullscreen", L"FullscreenWidth", L"FullscreenHeight",
        L"WindowWidth", L"WindowHeight", L"UserWindowWidth", L"UserWindowHeight",
        L"WindowMaximized", L"VSync", L"DynamicResolutionTargetFPS", L"UpscaleMethod",
        L"UpscaleQuality", L"AA", L"FrameGen", L"DLSSG", L"ReflexMode",
        L"TextureQuality", L"TextureFiltering", L"ShadowQuality", L"AmbientOcclusionQuality",
        L"LevelOfDetail", L"TerrainDetail", L"HairQuality", L"ScreenSpaceReflections",
        L"ParticleLighting", L"VolumetricFogQuality", L"ScreenSpaceShadows", L"Bloom",
        L"WaterCaustics", L"DOFQuality", L"MotionBlurScale", L"FilmGrainStrength",
        L"Vignette", L"ScreenEffects", L"LensFlares"};
    return keys;
}

using Values = std::vector<std::pair<const wchar_t*, uint32_t>>;

// The game's AmbientOcclusionQuality: 0 none, 1-2 SSAO, 3 XeGTAO, 4 HBAO+ (docs/NATIVE-STEREO.md).
// The owner (2026-12-15): never SSAO or SSAO+ for the grass's soft shadows: HBAO+, XeGTAO or none.
// SSAO keeps a history across frames, which flickers the grass's soft shadows in native stereo.
inline constexpr uint32_t kAoHbaoPlus = 4;
inline bool AoIsSsao(uint32_t ao) { return ao == 1 || ao == 2; }

// What to write for a profile (not for `own`, which puts the kept values back). In VR,
// dynamic resolution and frame generation are always off: one blurs the picture in the
// headset, and the other makes frames that the mod cannot pair. On an NVIDIA card, VR also
// turns Reflex off: it is NVIDIA Streamline's, which wraps the game's swapchain and queues
// that the mod hooks, and the mod had never been run with it.
inline Values GraphicsValues(const Profile& p, bool vr, bool nvidia = false, VrAa vrAa = VrAa::Keep,
                             bool gameFgPerEye = false) {
    // Always Window, whatever an old profile line said (Display, above). The window's size is the
    // Resolution: the desktop mirror, and the game's own size only if resolution.txt is not used.
    Values v = {{L"Fullscreen", 0},          {L"ExclusiveFullscreen", 0},
                {L"WindowWidth", p.width},   {L"WindowHeight", p.height},
                {L"UserWindowWidth", p.width}, {L"UserWindowHeight", p.height},
                {L"WindowMaximized", 0}};
    v.push_back({L"VSync", vr ? 0u : (p.vsync ? 1u : 0u)});
    v.push_back({L"UpscaleMethod", p.upscaler});
    v.push_back({L"UpscaleQuality", p.upscale});
    v.push_back({L"AA", p.aa});
    // game-fg: in VR the game's frame generation only where the mod runs it per eye; DLSS's never.
    const bool frameGen = vr ? p.frameGen && gameFgPerEye : p.frameGen;
    // 2026-12-15 (owner): in VR, where the mod runs the game's frame generation per eye, the player
    // picks it in the game's own menu: the launcher does not write FrameGen at all (no box in VR).
    if (!(vr && gameFgPerEye)) v.push_back({L"FrameGen", frameGen ? 1u : 0u});
    v.push_back({L"DLSSG", !vr && frameGen && p.upscaler == 1 ? 1u : 0u});
    if (vr) {
        v.push_back({L"DynamicResolutionTargetFPS", 0});
    }
    if (vr && nvidia) {
        v.push_back({L"ReflexMode", 0});
    }
    if (vr) {
        ApplyVrAa(vrAa, &v);  // the automatic choice (ChooseVrAa)
    }
    if (p.quality != Quality::Keep) {
        // The game's own Very High preset (tools/vr_graphics.ps1).
        const bool light = p.quality == Quality::Lighter;
        const Values preset = {
            {L"TextureQuality", 3}, {L"TextureFiltering", 3},
            {L"ShadowQuality", light ? 2u : 3u}, {L"AmbientOcclusionQuality", kAoHbaoPlus},
            {L"LevelOfDetail", 3}, {L"TerrainDetail", 2}, {L"HairQuality", 4},
            {L"ScreenSpaceReflections", light ? 1u : 3u},
            {L"ParticleLighting", light ? 1u : 3u},
            {L"VolumetricFogQuality", light ? 1u : 3u}, {L"ScreenSpaceShadows", 3},
            {L"Bloom", 1}, {L"WaterCaustics", 1}};
        v.insert(v.end(), preset.begin(), preset.end());
    }
    if (p.lensOff) {
        const Values lens = {{L"DOFQuality", 0}, {L"MotionBlurScale", 0},
                             {L"FilmGrainStrength", 0}, {L"Vignette", 0},
                             {L"ScreenEffects", 0}, {L"LensFlares", 0}};
        v.insert(v.end(), lens.begin(), lens.end());
    }
    return v;
}

// The player's own settings (`own`) in VR: kept, but frame generation off as in every VR
// profile (GraphicsValues): its made-up frames mix the eyes. Flat puts the player's own back.
inline void SetValue(Values* values, const wchar_t* key, uint32_t value) {
    for (auto& [name, v] : *values) {
        if (std::wcscmp(name, key) == 0) {
            v = value;
            return;
        }
    }
    values->push_back({key, value});
}

// The player's own settings in VR: kept, but in Window (Display, above), not maximized.
inline void WindowForVr(Values* values) {
    SetValue(values, L"Fullscreen", 0);
    SetValue(values, L"ExclusiveFullscreen", 0);
    SetValue(values, L"WindowMaximized", 0);
}

// The window's size for a Resolution, inside the monitor's work area less the window's frame
// (frameW x frameH): Windows would clamp a larger window and the game resize its swapchain to
// match. Scaled down in its own shape, rounded down to 8. The headset's size does not come from
// this (resolution.txt does), so a smaller window loses nothing in the headset.
inline std::pair<uint32_t, uint32_t> WindowFit(uint32_t w, uint32_t h, uint32_t workW, uint32_t workH,
                                               uint32_t frameW, uint32_t frameH) {
    if (!w || !h || workW <= frameW + 640 || workH <= frameH + 360) return {w, h};
    const double roomW = static_cast<double>(workW - frameW), roomH = static_cast<double>(workH - frameH);
    if (w <= roomW && h <= roomH) return {w, h};
    const double k = std::min(roomW / w, roomH / h);
    const auto down8 = [](double side) { return static_cast<uint32_t>(side / 8.0) * 8u; };
    return {down8(w * k), down8(h * k)};
}

// game-fg: the player's own settings in VR keep the game's FSR frame generation where the mod
// runs it per eye (`gameFgPerEye`); DLSS frame generation is always off in VR.
inline void FrameGenForVr(Values* values, bool gameFgPerEye) {
    const auto set = [&](const wchar_t* key) {
        for (auto& [name, v] : *values) {
            if (std::wcscmp(name, key) == 0) {
                v = 0;
                return;
            }
        }
        values->push_back({key, 0u});
    };
    if (!gameFgPerEye) set(L"FrameGen");
    set(L"DLSSG");
}

inline void FrameGenOffForVr(Values* values) { FrameGenForVr(values, false); }

// A profile as one line of the launcher's own file, and back. Bad lines give `fallback`.
inline std::wstring ProfileText(const Profile& p) {
    wchar_t text[160];
    std::swprintf(text, 160, L"%d %d %u %u %u %u %u %d %d %d %d", p.own ? 1 : 0,
                  static_cast<int>(p.display), p.width, p.height, p.upscaler, p.upscale, p.aa,
                  static_cast<int>(p.quality), p.vsync ? 1 : 0, p.frameGen ? 1 : 0,
                  p.lensOff ? 1 : 0);
    return text;
}

inline Profile ProfileFrom(const std::wstring& text, const Profile& fallback) {
    std::wistringstream in(text);
    int own, display, quality, vsync, frameGen, lensOff;
    uint32_t width, height, upscaler, upscale, aa;
    if (!(in >> own >> display >> width >> height >> upscaler >> upscale >> aa >> quality >>
          vsync >> frameGen >> lensOff) ||
        own < 0 || own > 1 || display < 0 || display > 2 || width < 640 || width > 16384 ||
        height < 360 || height > 16384 || upscaler > 3 || upscale > 4 || aa > 6 ||
        quality < 0 || quality > 2 || vsync < 0 || vsync > 1 || frameGen < 0 ||
        frameGen > 1 || lensOff < 0 || lensOff > 1) {
        return fallback;
    }
    Profile p;
    p.own = own == 1;
    p.display = Display::Windowed;  // always Window; an old line's Borderless or Fullscreen too
    (void)display;
    p.width = width;
    p.height = height;
    p.upscaler = upscaler;
    p.upscale = upscale;
    p.aa = aa;
    p.quality = static_cast<Quality>(quality);
    p.vsync = vsync == 1;
    p.frameGen = frameGen == 1;
    p.lensOff = lensOff == 1;
    return p;
}

// --- What the game gets at Play, value by value --------------------------------------------
//
// The owner (2026-12-14): "Double check that launcher settings actually take. I don't see my
// settings being set. I just get the same Very High preset each time." Before, every Play wrote
// the profile's values over the game's registry: the Very High preset (the default Quality, and
// every card but Performance) came back at each start over what the player had set in the game's
// own menu (AO 0, fog 0 ... at 09:58 became AO 2, fog 3), and "Keep my graphics" put back the
// values from before the mod's first start (for the owner, nearly Very High too). Now the newest
// pick wins, key by key:
// - the launcher's pick (a card, Quality, Resolution, No lens effects, Keep my graphics) at the
//   first Play, and whenever the profile changed since the last Play (GraphicsSignature);
// - otherwise a value the player changed in the game since the launcher wrote it is kept;
// - in VR, a few values are always set, whatever the pick: Window, no V-Sync, no frame
//   generation, no dynamic resolution, Reflex off on NVIDIA, and the VR upscaling (vr_aa.txt or
//   Automatic, ChooseVrAa).
// "Keep my graphics" in VR keeps the game's values as they are now (as set in the game), with
// those VR values; in Flat it puts back the values from before the mod (the mod off).

enum class GraphicsSource { Profile, Original, KeptAsSet, SetInGame, VrNeeds, VrUpscaling };

inline const char* GraphicsSourceName(GraphicsSource s) {
    switch (s) {
        case GraphicsSource::Profile: return "the launcher's pick";
        case GraphicsSource::Original: return "from before the mod (Keep my graphics, Flat)";
        case GraphicsSource::KeptAsSet: return "kept as set in the game (Keep my graphics)";
        case GraphicsSource::SetInGame: return "changed in the game since the last Play, kept";
        case GraphicsSource::VrNeeds: return "VR needs it";
        case GraphicsSource::VrUpscaling: return "VR upscaling";
        default: return "";
    }
}

// The GraphicsKeys() name for `name`, or nullptr (values from a file are only taken for these).
inline const wchar_t* GraphicsKeyOf(const std::wstring& name) {
    for (const wchar_t* key : GraphicsKeys()) {
        if (name == key) return key;
    }
    return nullptr;
}

// The pick a Play wrote: when it is the same at the next Play, the game's changes are kept.
inline std::wstring GraphicsSignature(const Profile& p, bool flat) {
    return (flat ? std::wstring(L"flat ") : std::wstring(L"vr ")) + ProfileText(p);
}

struct PlannedValue {
    const wchar_t* key;
    uint32_t value;
    GraphicsSource source;
    bool present = false;  // the game's registry has it (only those are written: this build's)
    uint32_t was = 0;      // its value before
    bool Write() const { return present && was != value; }
};

struct GraphicsInputs {
    Profile profile;
    bool flat = false;
    bool nvidia = false;
    VrAa vrAa = VrAa::Keep;
    Values current;            // the game's registry now
    Values originals;          // before the mod's first change
    Values lastWritten;        // what the last Play left; empty: none recorded
    std::wstring lastProfile;  // GraphicsSignature at that Play
    std::wstring pick;         // this Play's GraphicsSignature; empty: of `profile` (before a window fit)
    bool force = false;        // the pick wins everywhere (the Default button)
    bool gameFgPerEye = false; // game-fg: the game's FrameGen is left to the pick in VR (routed per eye)
};

// The keys a VR anti-aliasing pick sets (ApplyVrAa).
inline std::vector<const wchar_t*> VrAaKeys(VrAa aa) {
    switch (aa) {
        case VrAa::Smaa:
        case VrAa::Dlaa:
        case VrAa::FsrNative:
        case VrAa::XessNative: return {L"UpscaleMethod", L"AA"};
        case VrAa::Fsr:
        case VrAa::Dlss:
        case VrAa::Xess: return {L"UpscaleMethod", L"UpscaleQuality", L"AA"};
        default: return {};
    }
}

inline std::vector<PlannedValue> PlanGraphics(const GraphicsInputs& in) {
    const bool vr = !in.flat;
    std::vector<PlannedValue> plan;
    const auto find = [](const Values& values, const wchar_t* key, uint32_t* out) {
        for (const auto& [name, v] : values) {
            if (std::wcscmp(name, key) == 0) {
                *out = v;
                return true;
            }
        }
        return false;
    };
    const auto put = [&](const wchar_t* key, uint32_t value, GraphicsSource source) {
        const wchar_t* known = GraphicsKeyOf(key);
        if (!known) return;
        for (PlannedValue& p : plan) {
            if (std::wcscmp(p.key, known) == 0) {
                p.value = value;
                p.source = source;
                return;
            }
        }
        plan.push_back({known, value, source});
    };
    if (in.profile.own) {
        for (const auto& [name, value] : vr ? in.current : in.originals) {
            put(name, value, vr ? GraphicsSource::KeptAsSet : GraphicsSource::Original);
        }
    } else {
        for (const auto& [name, value] : GraphicsValues(in.profile, vr, in.nvidia, VrAa::Keep, in.gameFgPerEye)) {
            put(name, value, GraphicsSource::Profile);
        }
    }
    // The same pick as at the last Play: what the player changed in the game since then stays.
    const bool samePick =
        !in.force && !in.lastWritten.empty() && in.lastProfile == (in.pick.empty() ? GraphicsSignature(in.profile, in.flat) : in.pick);
    if (samePick) {
        for (PlannedValue& p : plan) {
            if (p.source != GraphicsSource::Profile && p.source != GraphicsSource::Original) continue;
            uint32_t now = 0, wrote = 0;
            if (find(in.current, p.key, &now) && find(in.lastWritten, p.key, &wrote) && now != wrote) {
                p.value = now;
                p.source = GraphicsSource::SetInGame;
            }
        }
    }
    if (vr) {
        for (const wchar_t* key : {L"Fullscreen", L"ExclusiveFullscreen", L"WindowMaximized", L"VSync",
                                   L"FrameGen", L"DLSSG", L"DynamicResolutionTargetFPS"}) {
            // game-fg: where the mod routes the game's frame generation per eye, FrameGen is the pick's.
            if (in.gameFgPerEye && std::wcscmp(key, L"FrameGen") == 0) continue;
            put(key, 0, GraphicsSource::VrNeeds);
        }
        if (in.nvidia) put(L"ReflexMode", 0, GraphicsSource::VrNeeds);
        // No SSAO in VR (kAoHbaoPlus): SSAO or SSAO+, from the pick or set in the game, becomes HBAO+.
        {
            uint32_t ao = 0;
            bool planned = false;
            for (const PlannedValue& p : plan) {
                if (std::wcscmp(p.key, L"AmbientOcclusionQuality") == 0) { ao = p.value; planned = true; }
            }
            if (!planned) planned = find(in.current, L"AmbientOcclusionQuality", &ao);
            if (planned && AoIsSsao(ao)) put(L"AmbientOcclusionQuality", kAoHbaoPlus, GraphicsSource::VrNeeds);
        }
        // The VR upscaling, over the values so far (Smaa keeps an AA that is off).
        Values values;
        for (const PlannedValue& p : plan) values.push_back({p.key, p.value});
        for (const wchar_t* key : VrAaKeys(in.vrAa)) {
            uint32_t now = 0;
            if (!find(values, key, &now) && find(in.current, key, &now)) values.push_back({key, now});
        }
        ApplyVrAa(in.vrAa, &values);
        for (const wchar_t* key : VrAaKeys(in.vrAa)) {
            uint32_t value = 0;
            if (find(values, key, &value)) put(key, value, GraphicsSource::VrUpscaling);
        }
    }
    for (PlannedValue& p : plan) p.present = find(in.current, p.key, &p.was);
    return plan;
}

// One launcher-log line for a planned value: "ShadowQuality 3 (the launcher's pick), written, was 0".
inline std::string PlannedLine(const PlannedValue& p) {
    std::string line;
    for (const wchar_t* c = p.key; *c; ++c) line += static_cast<char>(*c);  // the names are ASCII
    line += " " + std::to_string(p.value) + " (" + GraphicsSourceName(p.source) + ")";
    if (!p.present) line += ", not in this game's settings: not written";
    else if (p.Write()) line += ", written, was " + std::to_string(p.was);
    else line += ", already so";
    return line;
}

// --- Safe mode ------------------------------------------------------------------------

// The switches that safe mode sets aside for one start (as name.off): every extra that is
// turned on by a file. The core of the mod (the view in the headset, the hands and Jin's
// body) has no such file, so it stays.
inline std::vector<std::wstring> SafeModeAside() {
    std::vector<std::wstring> files;
    for (const Setting& s : Settings()) {
        if (s.kind == Kind::On) files.push_back(s.file);
    }
    return files;
}

// safe_mode.txt holds the files that were set aside, one a line, so that they can be put
// back. Only names from SafeModeAside() are taken from it.
inline std::vector<std::wstring> SafeModeList(const std::string& text) {
    std::vector<std::wstring> files;
    const std::vector<std::wstring> allowed = SafeModeAside();
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const std::wstring name(line.begin(), line.end());
        for (const std::wstring& ok : allowed) {
            if (name == ok) {
                files.push_back(name);
                break;
            }
        }
    }
    return files;
}

inline std::string SafeModeText(const std::vector<std::wstring>& files) {
    std::string text = "# TsushimaVR safe mode: these switches were set aside as .off for one start.\n";
    for (const std::wstring& file : files) {
        for (const wchar_t c : file) text += static_cast<char>(c);  // the names are ASCII
        text += "\n";
    }
    return text;
}

// --- Pages -----------------------------------------------------------------------------

// One line under each settings page's title.
inline const wchar_t* TabHint(Tab tab) {
    switch (tab) {
        case Tab::Sword: return L"How the katana and scabbard behave in your hands.";
        case Tab::Combat: return L"Hits, blocks and parries with the real blade.";
        case Tab::Hands: return L"How your hands meet the sword, the world and each other.";
        case Tab::Body: return L"How the samurai's body follows yours. Turn a part off if it feels wrong.";
        case Tab::Movement: return L"Room scale, comfort, climbing and riding.";
        case Tab::Picture: return L"What the headset shows, and how far shadows and grass reach.";
        case Tab::Debug: return L"Logging probes for bug reports, and fallbacks to old code.";
        default: return L"";
    }
}

// The launcher's views: Play is the home screen (the big Play button); every other page is a
// section of Settings. The numbers are TsushimaVR.exe --page N's, and stay as they were
// (System and Debug came after, then Comfort, then Controls). Mod is the developer's read-only
// list of the mod's switch files (Developer, on Help, or launcher_dev.txt). Debug (its rows are
// in that list now) and Comfort (turn_mode.txt and the vignette are mod files) are no longer
// shown (2026-12-10): the launcher edits none of the mod's settings.
enum class Page { Play, Graphics, Mod, Help, System, Debug, Comfort, Controls, Count };

inline const wchar_t* PageName(Page page) {
    switch (page) {
        case Page::Play: return L"Play";
        case Page::Graphics: return L"Graphics";
        case Page::Mod: return L"Mod";
        case Page::Help: return L"Help";
        case Page::System: return L"System";
        case Page::Debug: return L"Debug";
        case Page::Comfort: return L"Comfort";
        case Page::Controls: return L"Controls";
        default: return L"";
    }
}

// `dev`: the launcher's Developer box (or launcher_dev.txt).
inline bool PageShown(Page page, bool dev) {
    if (page == Page::Count || page == Page::Debug || page == Page::Comfort) return false;
    return dev || page != Page::Mod;
}

// The sections of Settings, in the order of its side bar: what players change first, then
// what helps when something is wrong, then the developer's list.
inline std::vector<Page> SettingsPages(bool dev) {
    std::vector<Page> pages;
    for (Page p : {Page::Controls, Page::Graphics, Page::System, Page::Help, Page::Mod}) {
        if (PageShown(p, dev)) pages.push_back(p);
    }
    return pages;
}

inline bool InSettings(Page page) { return page != Page::Play && page != Page::Count; }

// The side bar as a tree (the owner, 2026-12-04: "combine them all into System, and make
// Help, Mod and Debug children that you click into once you are in System"): Controls,
// Graphics, System; System's children show, indented, only while System or one of them is open.
inline bool SystemChild(Page page) {
    return page == Page::Help || page == Page::Mod || page == Page::Debug;
}

inline bool NavShown(Page item, Page open) {
    return !SystemChild(item) || open == Page::System || SystemChild(open);
}

// The page to open for --page N: Play if N is not a page, or not one this launcher shows.
inline Page OpenPage(int asked, bool dev) {
    if (asked < 0 || asked >= static_cast<int>(Page::Count)) return Page::Play;
    const Page page = static_cast<Page>(asked);
    return PageShown(page, dev) ? page : Page::Play;
}

// --- Presets: the cards on the Play page ------------------------------------------------

enum class Preset { Recommended, Performance, Quality, Custom, Flat, Count };

struct PresetInfo {
    const wchar_t* name;
    const wchar_t* line;  // what it does, in a few words
    bool tested;          // played in the headset with these graphics
};

inline PresetInfo PresetText(Preset p) {
    switch (p) {
        case Preset::Recommended:
            return {L"Recommended", L"Very High, 1440p", true};
        case Preset::Performance:
            return {L"Performance", L"Lighter, 1080p", false};
        case Preset::Quality:
            return {L"Quality", L"4K", false};
        case Preset::Custom:
            return {L"Custom", L"Your choices", false};
        case Preset::Flat:
            return {L"Flat", L"Screen, mod off", true};
        default:
            return {L"", L"", false};
    }
}

// The VR graphics of a preset. Custom and Flat have none of their own: the recommended.
inline Profile PresetProfile(Preset preset) {
    Profile p = VrProfile();
    // Nothing temporal in VR for now (no upscaler: they all blend frames, and the eyes
    // alternate); Performance renders fewer pixels instead, Quality more.
    if (preset == Preset::Performance) {
        p.width = 1920;
        p.height = 1080;
        p.quality = Quality::Lighter;
    } else if (preset == Preset::Quality) {
        p.width = 3840;
        p.height = 2160;
    }
    return p;
}

// Which card is lit for this VR profile and mode.
inline Preset MatchPreset(const Profile& vr, bool flat) {
    if (flat) {
        return Preset::Flat;
    }
    for (Preset p : {Preset::Recommended, Preset::Performance, Preset::Quality}) {
        if (ProfileText(vr) == ProfileText(PresetProfile(p))) {
            return p;
        }
    }
    return Preset::Custom;
}

// --- Status: what the mod needs, and how to fix what is missing -------------------------

enum class Build { Checking, Supported, Other, Unreadable };

enum class Level { Ok, Note, Problem, Waiting };

enum class Fix { None, Browse, OpenFolder, GetVigem, GetVcRuntime, InstallGuide, Install, Update };

// What the launcher found. Gathering it is Windows code; judging it is here.
struct Facts {
    bool gameFound = false;
    Build build = Build::Checking;
    std::wstring buildLabel;  // the supported version, as the player sees it
    bool mod = false;         // tsushimavr.asi
    std::wstring loader;      // the ASI loader's file name, or empty
    bool vigem = false;       // ViGEmBus installed (legacy)
    bool vigemAsked = false;  // vr_input.txt asks for the legacy virtual pad (`vigem`)
    bool vcRuntime = false;
    size_t runtimes = 0;          // OpenXR runtimes installed
    std::wstring activeRuntime;   // Windows' active one, as a name
    bool running = false;         // the game
    // The update check (Installer.h): a row when shown. updateFix is Install or Update when
    // the launcher can install a release itself; then a missing mod or loader points there too.
    bool updateShown = false;
    Level updateLevel = Level::Note;
    std::wstring updateText;
    Fix updateFix = Fix::None;
};

struct StatusCheck {
    Level level;
    const wchar_t* what;  // the thing checked, short
    std::wstring detail;  // what was found, or what to do
    Fix fix;
    bool needed;  // VR cannot work without it (flat only needs the game)
};

inline const wchar_t* FixLabel(Fix fix) {
    switch (fix) {
        case Fix::Browse: return L"Browse";
        case Fix::OpenFolder: return L"Folder";
        case Fix::GetVigem: return L"ViGEmBus";
        case Fix::GetVcRuntime: return L"Runtime";
        case Fix::InstallGuide: return L"Guide";
        case Fix::Install: return L"Install";
        case Fix::Update: return L"Update";
        default: return L"";
    }
}

// A web page for the fixes that are a download. Empty for the others.
inline const wchar_t* FixUrl(Fix fix) {
    switch (fix) {
        case Fix::GetVigem: return L"https://github.com/nefarius/ViGEmBus/releases";
        case Fix::GetVcRuntime: return L"https://aka.ms/vs/17/release/vc_redist.x64.exe";
        default: return L"";
    }
}

inline std::vector<StatusCheck> Checks(const Facts& f) {
    std::vector<StatusCheck> out;
    if (!f.gameFound) {
        out.push_back({Level::Problem, L"Game", L"Not found",
                       Fix::Browse, true});
        return out;
    }
    switch (f.build) {
        case Build::Checking:
            out.push_back({Level::Waiting, L"Version", L"Checking...", Fix::None, false});
            break;
        case Build::Supported:
            out.push_back({Level::Ok, L"Version", L"Supported, " + f.buildLabel, Fix::None, false});
            break;
        case Build::Other:
            out.push_back({Level::Problem, L"Version",
                           L"Not " + f.buildLabel + L": mod off",
                           Fix::None, true});
            break;
        case Build::Unreadable:
            out.push_back({Level::Note, L"Version", L"Unreadable",
                           Fix::None, false});
            break;
    }
    // With a release the launcher can install, a missing file is fixed by installing it.
    const Fix install = f.updateFix == Fix::Install || f.updateFix == Fix::Update ? f.updateFix : Fix::InstallGuide;
    out.push_back(f.mod ? StatusCheck{Level::Ok, L"Mod", L"Installed", Fix::None, true}
                        : StatusCheck{Level::Problem, L"Mod", L"Not installed",
                                install, true});
    if (f.updateShown) {
        out.push_back({f.updateLevel, L"Release", f.updateText, f.updateFix, false});
    }
    out.push_back(!f.loader.empty()
                      ? StatusCheck{Level::Ok, L"Loader", f.loader, Fix::None, true}
                      : StatusCheck{Level::Problem, L"Loader", L"Missing",
                              install, true});
    // ViGEmBus is legacy (2026-12-15): the VR controllers go into the game's own pad object, no
    // driver. Never needed; a note only when vr_input.txt asks for the virtual pad (`vigem`).
    if (f.vigemAsked) {
        out.push_back(f.vigem ? StatusCheck{Level::Ok, L"ViGEmBus", L"Installed (vr_input.txt vigem, legacy)",
                                            Fix::None, false}
                              : StatusCheck{Level::Note, L"ViGEmBus",
                                            L"Missing: vr_input.txt asks vigem (legacy); the game's own pad is used",
                                            Fix::GetVigem, false});
    } else {
        out.push_back({Level::Ok, L"Controllers", L"The game's own pad, no driver needed", Fix::None, false});
    }
    // No Visual C++ runtime check: the mod and the launcher carry their own (static) since
    // 2026-12-02 ("drop the VC++ runtime").
    if (f.runtimes == 0) {
        out.push_back({Level::Problem, L"Headset",
                       L"No OpenXR runtime", Fix::None, true});
    } else {
        out.push_back({Level::Ok, L"Headset",
                       f.activeRuntime.empty() ? std::wstring(L"OpenXR ready")
                                               : f.activeRuntime,
                       Fix::None, true});
    }
    if (f.running) {
        out.push_back({Level::Note, L"Game", L"Running",
                       Fix::None, false});
    }
    return out;
}

// How many problems stop the chosen mode.
inline int Blockers(const std::vector<StatusCheck>& checks, bool flat) {
    int n = 0;
    for (const StatusCheck& c : checks) {
        const bool stops = flat ? c.fix == Fix::Browse : c.needed;
        n += c.level == Level::Problem && stops ? 1 : 0;
    }
    return n;
}

// The line at the top of the Play page.
inline std::wstring Summary(const std::vector<StatusCheck>& checks, bool flat) {
    for (const StatusCheck& c : checks) {
        if (c.fix == Fix::Browse && c.level == Level::Problem) return L"Find the game";
    }
    const int n = Blockers(checks, flat);
    if (n == 0) {
        for (const StatusCheck& c : checks) {
            if (c.level == Level::Waiting) return L"Checking...";
        }
        return flat ? L"Ready, flat" : L"Ready for VR";
    }
    return std::to_wstring(n) + L" to fix";
}

// The home screen's one line under Play, and its one button: the first thing that stops the
// chosen mode, with its fix; else the summary ("Ready to play in VR.").
struct HomeStatus {
    Level level = Level::Ok;
    std::wstring line;
    Fix fix = Fix::None;
};

inline HomeStatus Home(const std::vector<StatusCheck>& checks, bool flat) {
    HomeStatus h;
    for (const StatusCheck& c : checks) {
        const bool stops = flat ? c.fix == Fix::Browse : c.needed;
        if (c.level == Level::Problem && stops) {
            const int n = Blockers(checks, flat);
            h.level = Level::Problem;
            h.line = std::wstring(c.what) + L": " + c.detail;
            if (n > 1) h.line += L"  ·  " + std::to_wstring(n - 1) + L" more";
            h.fix = c.fix;
            return h;
        }
    }
    h.line = Summary(checks, flat);
    h.level = h.line == L"Checking..." ? Level::Waiting : Level::Ok;
    return h;
}

// --- Skip launcher ---------------------------------------------------------------------------
//
// With "Skip launcher" ticked (skip_launcher=1 in tsushimavr_launcher.ini), opening
// TsushimaVR.exe counts down 3 seconds on the home screen and then plays as last set (the
// settings are the files in the game folder, as the last Play wrote them). It only skips
// after a start that went well, and never past something the player must see: a held Shift,
// a failed last start (safe mode is offered as always), a new release (shown once), or
// something that stops VR.

enum class SkipWhy {
    Skip,          // play now
    Wait,          // still checking (the game's version, GitHub): ask again in a moment
    Off,           // not ticked
    Shift,         // Shift held while the launcher opened
    NoGame,
    Running,       // the game runs already
    StereoFailed,  // native stereo failed at the last start (native_stereo_failed.txt, not seen)
    NoGoodStart,   // no start on record yet that reached the headset (or the screen, flat)
    LastFailed,    // the last start failed (the launcher offers safe mode)
    SafeMode,      // the last start was in safe mode: not the player's settings
    Update,        // a release not shown before
    Blocked,       // something stops the chosen mode (the home screen says what)
};

struct SkipInput {
    bool enabled = false;
    bool shift = false;
    bool gameFound = false;
    bool gameRunning = false;
    bool flat = false;
    bool lastFound = false;      // tsushimavr_progress.txt has a start
    int lastStage = 0;           // progress::Stage of that start
    bool lastFailed = false;     // progress::OfferSafeMode for it
    bool lastSafeMode = false;
    bool stereoFailed = false;   // ShowStereoFailure(native_stereo_failed.txt)
    bool checking = false;       // the game's version or the update check not done yet
    std::wstring offeredTag;     // a release offered (Install / Update), or empty
    std::wstring seenTag;        // the last one the launcher showed (update_seen=)
    std::vector<StatusCheck> checks;
};

// progress::Stage values (core/LaunchProgress.h), without including it here.
inline constexpr int kStageFlat = 2;
inline constexpr int kStageFirstXrFrame = 6;

inline SkipWhy DecideSkip(const SkipInput& in) {
    if (!in.enabled) return SkipWhy::Off;
    if (in.shift) return SkipWhy::Shift;
    if (!in.gameFound) return SkipWhy::NoGame;
    if (in.gameRunning) return SkipWhy::Running;
    if (in.stereoFailed) return SkipWhy::StereoFailed;
    if (in.lastFound && in.lastFailed) return SkipWhy::LastFailed;
    if (in.lastFound && in.lastSafeMode) return SkipWhy::SafeMode;
    // A good start: it reached the headset (VR), or the game ran flat.
    const bool good = in.lastFound && (in.flat ? in.lastStage == kStageFlat || in.lastStage >= kStageFirstXrFrame
                                               : in.lastStage >= kStageFirstXrFrame);
    if (!good) return SkipWhy::NoGoodStart;
    if (in.checking) return SkipWhy::Wait;
    if (!in.offeredTag.empty() && in.offeredTag != in.seenTag) return SkipWhy::Update;
    if (Blockers(in.checks, in.flat) > 0) return SkipWhy::Blocked;
    return SkipWhy::Skip;
}

// Why the launcher opened after all, in one line (empty when it plays, waits, or is off).
inline std::wstring SkipText(SkipWhy why) {
    switch (why) {
        case SkipWhy::Shift: return L"Not skipped: Shift held";
        case SkipWhy::NoGame: return L"Not skipped: no game";
        case SkipWhy::Running: return L"Not skipped: game running";
        case SkipWhy::StereoFailed: return L"Not skipped: native stereo failed";
        case SkipWhy::NoGoodStart: return L"Not skipped: no good start yet";
        case SkipWhy::LastFailed: return L"Not skipped: last start failed";
        case SkipWhy::SafeMode: return L"Not skipped: last start safe";
        case SkipWhy::Update: return L"Not skipped: new release";
        case SkipWhy::Blocked: return L"Not skipped: fix below";
        default: return {};
    }
}

// The safe mode launcher: TsushimaVR.exe --safe (TsushimaVR-safe-mode.bat), or Shift held
// while it opens. It never plays by itself, turns Skip launcher off (saved), and offers the
// mod's safe mode start (the extras off for one start) and Flat on the home screen: the way
// out of a start that loops, or to play flat.
struct StartMode {
    bool safe = false;
    bool shift = false;  // safe because Shift was held
};

inline StartMode StartModeFrom(const std::vector<std::wstring>& args, bool shiftHeld) {
    StartMode m;
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i] == L"--safe" || args[i] == L"/safe") m.safe = true;
    }
    if (shiftHeld && !m.safe) {
        m.safe = true;
        m.shift = true;
    }
    return m;
}

inline std::wstring SafeModeLine(const StartMode& m) {
    if (!m.safe) return {};
    return m.shift ? L"Safe mode, Shift held"
                   : L"Safe mode";
}

// --- Diagnostics -------------------------------------------------------------------------

inline constexpr const wchar_t* kLogFile = L"tsushimavr.log";              // the mod's, this session
inline constexpr const wchar_t* kManifest = L"TsushimaVR\\manifest.txt";  // a release's

// The last `count` lines of a text, without a last empty one.
inline std::string LastLines(const std::string& text, int count) {
    size_t end = text.size();
    while (end > 0 && (text[end - 1] == '\n' || text[end - 1] == '\r')) --end;
    size_t start = end;
    for (int lines = 0; start > 0; --start) {
        if (text[start - 1] == '\n' && ++lines == count) break;
    }
    return text.substr(start, end - start);
}

// The commit in a release's manifest.txt ("commit: <sha>"), or empty: a development build.
inline std::string ReleaseCommit(const std::string& manifest) {
    const std::string key = "commit: ";
    size_t at = manifest.find(key);
    if (at == std::string::npos || (at > 0 && manifest[at - 1] != '\n')) return {};
    at += key.size();
    size_t end = at;
    while (end < manifest.size() && std::isxdigit(static_cast<unsigned char>(manifest[end]))) ++end;
    return end - at >= 7 ? manifest.substr(at, end - at) : std::string{};
}

inline const wchar_t* LevelMark(Level level) {
    switch (level) {
        case Level::Ok: return L"ok";
        case Level::Note: return L"note";
        case Level::Problem: return L"PROBLEM";
        default: return L"...";
    }
}

// One line of the System page, and of the report: what (empty for a "before Play" item),
// what was found, and how it looks.
struct InfoLine {
    Level level = Level::Ok;
    std::wstring what;
    std::wstring text;
};

struct ReportInput {
    std::wstring release;  // the commit, or empty
    std::vector<StatusCheck> checks;
    bool flat = false;
    std::wstring runtime;  // the chosen one, or empty for Windows'
    Profile vr;
    std::vector<InfoLine> beforePlay;  // the System page's "Before Play" (Preflight.h)
    std::vector<InfoLine> system;      // this PC, other programs, the last start
    std::vector<std::wstring> files;   // the setting files in the game folder
    std::wstring logTail;
};

// A plain text for a bug report: what a tester pastes.
inline std::wstring Report(const ReportInput& in) {
    std::wstring r = std::wstring(kProductName) + L" report\r\n";
    r += L"release: " + (in.release.empty() ? std::wstring(L"development build") : in.release) + L"\r\n";
    r += std::wstring(L"mode: ") + (in.flat ? L"flat" : L"VR") + L"\r\n";
    r += L"headset runtime: " + (in.runtime.empty() ? std::wstring(L"Windows' active") : in.runtime) + L"\r\n";
    r += L"VR graphics: " + std::wstring(PresetText(MatchPreset(in.vr, false)).name) + L" (" +
         ProfileText(in.vr) + L")\r\n\r\nchecks:\r\n";
    for (const StatusCheck& c : in.checks) {
        r += std::wstring(L"  ") + LevelMark(c.level) + L"  " + c.what + L": " + c.detail + L"\r\n";
    }
    if (!in.beforePlay.empty()) r += L"\r\nbefore play:\r\n";
    for (const InfoLine& line : in.beforePlay) {
        r += std::wstring(L"  ") + LevelMark(line.level) + L"  " + line.text + L"\r\n";
    }
    if (!in.system.empty()) r += L"\r\nsystem:\r\n";
    for (const InfoLine& line : in.system) {
        r += L"  " + line.what + L": " + line.text + L"\r\n";
    }
    r += L"\r\nsetting files:";
    for (const std::wstring& f : in.files) r += L" " + f;
    if (in.files.empty()) r += L" none";
    r += L"\r\n\r\nend of " + std::wstring(kLogFile) + L":\r\n";
    r += in.logTail.empty() ? std::wstring(L"(no log yet: it is written when the game starts)") : in.logTail;
    return r + L"\r\n";
}

}  // namespace tsv::launcher
