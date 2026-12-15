#pragma once

// controller-profiles (feat/steam-frame-bindings, 2026-12-15): the OpenXR suggested bindings for
// every controller the mod knows, as one table (docs/STEAM-FRAME.md). Until today only Oculus
// Touch was suggested and every other controller ran through the runtime's remap (SteamVR's
// binding UI). Now each profile whose extension the runtime lists gets its own bindings, mapping
// every action the mod has (HeadTracking.cpp CreateActions), and what a controller lacks has a
// written fallback (kFallbacks).
//
// Component paths are the Khronos registry's (OpenXR-SDK-Source specification/registry/xr.xml);
// the Steam Frame's are Valve's (partner.steamgames.com/doc/steamhardware/steamframe/input).
// Trackpad press zones use XR_EXT_dpad_binding when the runtime lists it (Need::Dpad); without
// it the plain trackpad click stands in (Need::NoDpad).
//
// controller_profiles.txt: empty suggests every profile the runtime supports; "touch" suggests
// only Oculus Touch (the old behaviour). No Windows or OpenXR code here:
// tests/controller_bindings_selftest.cpp checks every path against the registry's components.

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace tsv::bindings {

inline constexpr const wchar_t* kSwitchFile = L"controller_profiles.txt";
inline constexpr const char* kDpadExtension = "XR_EXT_dpad_binding";

// The mod's actions, in CreateActions' order (HeadTracking.cpp).
enum class Act : uint8_t {
    A, B, X, Y, Menu, LStick, RStick, StickTouch, RestTouch, Trigger, Grip, Stick, HandPose,
    AimPose, Haptic, Count
};
inline constexpr int kActs = static_cast<int>(Act::Count);

// The action's name as CreateActions gives it.
inline const char* ActName(Act a) {
    switch (a) {
        case Act::A: return "a";
        case Act::B: return "b";
        case Act::X: return "x";
        case Act::Y: return "y";
        case Act::Menu: return "menu";
        case Act::LStick: return "lstick";
        case Act::RStick: return "rstick";
        case Act::StickTouch: return "lsticktouch";
        case Act::RestTouch: return "lresttouch";
        case Act::Trigger: return "trigger";
        case Act::Grip: return "grip";
        case Act::Stick: return "stick";
        case Act::HandPose: return "handpose";
        case Act::AimPose: return "aimpose";
        case Act::Haptic: return "haptic";
        case Act::Count: break;
    }
    return "?";
}

// The hand the mod reads the action on (HeadTracking.cpp BoolState/ReadRawEdges): 0 left, 1 right,
// 2 both. A binding on the other hand would never be read.
inline int ReadHand(Act a) {
    switch (a) {
        case Act::A: case Act::B: case Act::RStick: return 1;
        case Act::X: case Act::Y: case Act::Menu: case Act::LStick: return 0;
        default: return 2;
    }
}

enum class Need : uint8_t {
    Always,  // suggested always
    Dpad,    // only with XR_EXT_dpad_binding
    NoDpad,  // only without it (the stand-in for a Dpad binding)
};

struct Binding {
    Act act;
    const char* path;
    Need need = Need::Always;
};

struct Profile {
    const char* path;
    const char* extension;  // nullptr: core OpenXR 1.0
    const char* name;       // for the log
    const Binding* bindings;
    int count;
};

// What a player does without the input (docs/STEAM-FRAME.md section 4). `dpadOnly`: the gap is
// there only without XR_EXT_dpad_binding.
struct Fallback {
    const char* profile;
    Act act;
    bool dpadOnly;
    const char* text;
};

#define TSV_HANDS(act, sub) {act, "/user/hand/left" sub}, {act, "/user/hand/right" sub}
#define TSV_POSES                                                                    \
    TSV_HANDS(Act::HandPose, "/input/grip/pose"), TSV_HANDS(Act::AimPose, "/input/aim/pose"), \
        TSV_HANDS(Act::Haptic, "/output/haptic")

// Oculus Touch: the mod's own layout (unchanged from CreateActions before 2026-12-15).
inline constexpr Binding kTouch[] = {
    {Act::A, "/user/hand/right/input/a/click"},
    {Act::B, "/user/hand/right/input/b/click"},
    {Act::X, "/user/hand/left/input/x/click"},
    {Act::Y, "/user/hand/left/input/y/click"},
    {Act::Menu, "/user/hand/left/input/menu/click"},
    {Act::LStick, "/user/hand/left/input/thumbstick/click"},
    {Act::RStick, "/user/hand/right/input/thumbstick/click"},
    TSV_HANDS(Act::StickTouch, "/input/thumbstick/touch"),  // controller overlay, thumb sense
    TSV_HANDS(Act::RestTouch, "/input/thumbrest/touch"),    // horse call
    TSV_HANDS(Act::Trigger, "/input/trigger/value"),
    TSV_HANDS(Act::Grip, "/input/squeeze/value"),
    TSV_HANDS(Act::Stick, "/input/thumbstick"),
    TSV_POSES,
};

// Valve Index (knuckles): A/B on both hands; the left's are X/Y. The system button is SteamVR's,
// so the menu is a firm press of the left trackpad (its force, thresholded by the runtime); the
// thumb on the trackpad stands in for Touch's thumb rest.
inline constexpr Binding kIndex[] = {
    {Act::A, "/user/hand/right/input/a/click"},
    {Act::B, "/user/hand/right/input/b/click"},
    {Act::X, "/user/hand/left/input/a/click"},
    {Act::Y, "/user/hand/left/input/b/click"},
    {Act::Menu, "/user/hand/left/input/trackpad/force"},
    {Act::LStick, "/user/hand/left/input/thumbstick/click"},
    {Act::RStick, "/user/hand/right/input/thumbstick/click"},
    TSV_HANDS(Act::StickTouch, "/input/thumbstick/touch"),
    TSV_HANDS(Act::RestTouch, "/input/trackpad/touch"),
    TSV_HANDS(Act::Trigger, "/input/trigger/value"),
    TSV_HANDS(Act::Grip, "/input/squeeze/value"),
    TSV_HANDS(Act::Stick, "/input/thumbstick"),
    TSV_POSES,
};

// HTC Vive wands: the trackpad is the stick; its press zones (dpad binding) are the buttons:
// down A/X, up B/Y, centre the stick click (the right centre held: recenter). The right menu
// button is B too, so B works without dpad binding.
inline constexpr Binding kVive[] = {
    {Act::A, "/user/hand/right/input/trackpad/dpad_down", Need::Dpad},
    {Act::B, "/user/hand/right/input/menu/click"},
    {Act::B, "/user/hand/right/input/trackpad/dpad_up", Need::Dpad},
    {Act::X, "/user/hand/left/input/trackpad/dpad_down", Need::Dpad},
    {Act::Y, "/user/hand/left/input/trackpad/dpad_up", Need::Dpad},
    {Act::Menu, "/user/hand/left/input/menu/click"},
    {Act::LStick, "/user/hand/left/input/trackpad/dpad_center", Need::Dpad},
    {Act::LStick, "/user/hand/left/input/trackpad/click", Need::NoDpad},
    {Act::RStick, "/user/hand/right/input/trackpad/dpad_center", Need::Dpad},
    {Act::RStick, "/user/hand/right/input/trackpad/click", Need::NoDpad},
    TSV_HANDS(Act::StickTouch, "/input/trackpad/touch"),
    TSV_HANDS(Act::Trigger, "/input/trigger/value"),
    TSV_HANDS(Act::Grip, "/input/squeeze/click"),
    TSV_HANDS(Act::Stick, "/input/trackpad"),
    TSV_POSES,
};

// Windows Mixed Reality: a stick and a trackpad; the trackpad's zones are the face buttons
// (without dpad binding its click is A/X).
inline constexpr Binding kWmr[] = {
    {Act::A, "/user/hand/right/input/trackpad/dpad_down", Need::Dpad},
    {Act::A, "/user/hand/right/input/trackpad/click", Need::NoDpad},
    {Act::B, "/user/hand/right/input/menu/click"},
    {Act::B, "/user/hand/right/input/trackpad/dpad_up", Need::Dpad},
    {Act::X, "/user/hand/left/input/trackpad/dpad_down", Need::Dpad},
    {Act::X, "/user/hand/left/input/trackpad/click", Need::NoDpad},
    {Act::Y, "/user/hand/left/input/trackpad/dpad_up", Need::Dpad},
    {Act::Menu, "/user/hand/left/input/menu/click"},
    {Act::LStick, "/user/hand/left/input/thumbstick/click"},
    {Act::RStick, "/user/hand/right/input/thumbstick/click"},
    TSV_HANDS(Act::Trigger, "/input/trigger/value"),
    TSV_HANDS(Act::Grip, "/input/squeeze/click"),
    TSV_HANDS(Act::Stick, "/input/thumbstick"),
    TSV_POSES,
};

// HP Reverb G2: Touch's layout without touch sensors.
inline constexpr Binding kHp[] = {
    {Act::A, "/user/hand/right/input/a/click"},
    {Act::B, "/user/hand/right/input/b/click"},
    {Act::X, "/user/hand/left/input/x/click"},
    {Act::Y, "/user/hand/left/input/y/click"},
    {Act::Menu, "/user/hand/left/input/menu/click"},
    {Act::LStick, "/user/hand/left/input/thumbstick/click"},
    {Act::RStick, "/user/hand/right/input/thumbstick/click"},
    TSV_HANDS(Act::Trigger, "/input/trigger/value"),
    TSV_HANDS(Act::Grip, "/input/squeeze/value"),
    TSV_HANDS(Act::Stick, "/input/thumbstick"),
    TSV_POSES,
};

// Pico 4: Touch's layout without the thumb rest.
inline constexpr Binding kPico4[] = {
    {Act::A, "/user/hand/right/input/a/click"},
    {Act::B, "/user/hand/right/input/b/click"},
    {Act::X, "/user/hand/left/input/x/click"},
    {Act::Y, "/user/hand/left/input/y/click"},
    {Act::Menu, "/user/hand/left/input/menu/click"},
    {Act::LStick, "/user/hand/left/input/thumbstick/click"},
    {Act::RStick, "/user/hand/right/input/thumbstick/click"},
    TSV_HANDS(Act::StickTouch, "/input/thumbstick/touch"),
    TSV_HANDS(Act::Trigger, "/input/trigger/value"),
    TSV_HANDS(Act::Grip, "/input/squeeze/value"),
    TSV_HANDS(Act::Stick, "/input/thumbstick"),
    TSV_POSES,
};

// Khronos simple controller: select is the trigger, the left menu the menu, the right menu B.
inline constexpr Binding kSimple[] = {
    {Act::B, "/user/hand/right/input/menu/click"},
    {Act::Menu, "/user/hand/left/input/menu/click"},
    TSV_HANDS(Act::Trigger, "/input/select/click"),
    TSV_POSES,
};

// Steam Frame: A/B/X/Y are all on the right controller, a D-pad on the left. The mod reads X/Y on
// the left hand, so they are the D-pad's down and up (where Touch's X and Y sit); the menu is View.
inline constexpr Binding kFrame[] = {
    {Act::A, "/user/hand/right/input/a/click"},
    {Act::B, "/user/hand/right/input/b/click"},
    {Act::X, "/user/hand/left/input/dpad_down/click"},
    {Act::Y, "/user/hand/left/input/dpad_up/click"},
    {Act::Menu, "/user/hand/left/input/view/click"},
    {Act::LStick, "/user/hand/left/input/thumbstick/click"},
    {Act::RStick, "/user/hand/right/input/thumbstick/click"},
    TSV_HANDS(Act::StickTouch, "/input/thumbstick/touch"),
    TSV_HANDS(Act::Trigger, "/input/trigger/value"),
    TSV_HANDS(Act::Grip, "/input/squeeze/value"),
    TSV_HANDS(Act::Stick, "/input/thumbstick"),
    TSV_POSES,
};

#undef TSV_POSES
#undef TSV_HANDS

template <int N>
constexpr Profile MakeProfile(const char* path, const char* ext, const char* name,
                              const Binding (&b)[N]) {
    return Profile{path, ext, name, b, N};
}

// Touch first: it is the one that must take (the others are extra).
inline constexpr Profile kProfiles[] = {
    MakeProfile("/interaction_profiles/oculus/touch_controller", nullptr, "Oculus Touch", kTouch),
    MakeProfile("/interaction_profiles/valve/index_controller", nullptr, "Valve Index", kIndex),
    MakeProfile("/interaction_profiles/htc/vive_controller", nullptr, "HTC Vive wand", kVive),
    MakeProfile("/interaction_profiles/microsoft/motion_controller", nullptr,
                "Windows Mixed Reality", kWmr),
    MakeProfile("/interaction_profiles/hp/mixed_reality_controller",
                "XR_EXT_hp_mixed_reality_controller", "HP Reverb G2", kHp),
    MakeProfile("/interaction_profiles/bytedance/pico4_controller", "XR_BD_controller_interaction",
                "Pico 4", kPico4),
    MakeProfile("/interaction_profiles/khr/simple_controller", nullptr, "Khronos simple", kSimple),
    MakeProfile("/interaction_profiles/valve/frame_controller_valve",
                "XR_VALVE_frame_controller_interaction", "Steam Frame", kFrame),
};
inline constexpr int kProfileCount = static_cast<int>(sizeof(kProfiles) / sizeof(kProfiles[0]));

inline constexpr Fallback kFallbacks[] = {
    // The thumb rest (horse call): HorseCall.h falls back to the thumb on the stick.
    {"/interaction_profiles/htc/vive_controller", Act::RestTouch, false,
     "horse call: the thumb on the trackpad (stick touch), game/HorseCall.h"},
    {"/interaction_profiles/microsoft/motion_controller", Act::RestTouch, false,
     "horse call: no thumb sensor; the game's own call (D-pad) through the menus"},
    {"/interaction_profiles/hp/mixed_reality_controller", Act::RestTouch, false,
     "horse call: no thumb sensor; the game's own call (D-pad) through the menus"},
    {"/interaction_profiles/bytedance/pico4_controller", Act::RestTouch, false,
     "horse call: the thumb on the stick (stick touch), game/HorseCall.h"},
    {"/interaction_profiles/valve/frame_controller_valve", Act::RestTouch, false,
     "horse call: the thumb on the stick (stick touch), game/HorseCall.h"},
    {"/interaction_profiles/khr/simple_controller", Act::RestTouch, false,
     "horse call: the game's own call (D-pad) through the menus"},
    // The stick touch (controller overlay, thumb sense: both read -1 "not there").
    {"/interaction_profiles/microsoft/motion_controller", Act::StickTouch, false,
     "overlay shows on a stick move; thumb sense keeps its button path"},
    {"/interaction_profiles/hp/mixed_reality_controller", Act::StickTouch, false,
     "overlay shows on a stick move; thumb sense keeps its button path"},
    {"/interaction_profiles/khr/simple_controller", Act::StickTouch, false,
     "no stick: nothing to show"},
    // Vive without dpad binding: the trackpad click is the stick click.
    {"/interaction_profiles/htc/vive_controller", Act::A, true,
     "needs XR_EXT_dpad_binding (pad down); else bind it in SteamVR's binding UI"},
    {"/interaction_profiles/htc/vive_controller", Act::X, true,
     "needs XR_EXT_dpad_binding (pad down); else bind it in SteamVR's binding UI"},
    {"/interaction_profiles/htc/vive_controller", Act::Y, true,
     "needs XR_EXT_dpad_binding (pad up); else bind it in SteamVR's binding UI"},
    {"/interaction_profiles/microsoft/motion_controller", Act::Y, true,
     "needs XR_EXT_dpad_binding (pad up); else bind it in the runtime's binding UI"},
    // The simple controller: room scale, trigger, menu and B only.
    {"/interaction_profiles/khr/simple_controller", Act::A, false, "no button; runtime binding UI"},
    {"/interaction_profiles/khr/simple_controller", Act::X, false, "no button; runtime binding UI"},
    {"/interaction_profiles/khr/simple_controller", Act::Y, false, "no button; runtime binding UI"},
    {"/interaction_profiles/khr/simple_controller", Act::LStick, false,
     "crouch is physical (duck, game/Crouch.h)"},
    {"/interaction_profiles/khr/simple_controller", Act::RStick, false,
     "recenter: the runtime's own (system menu)"},
    {"/interaction_profiles/khr/simple_controller", Act::Grip, false,
     "no grip: the trigger is the only analog input"},
    {"/interaction_profiles/khr/simple_controller", Act::Stick, false,
     "no stick: room-scale movement only"},
};

// The bindings to suggest for a profile, with or without dpad binding.
inline std::vector<Binding> Select(const Profile& p, bool dpad) {
    std::vector<Binding> out;
    for (int i = 0; i < p.count; ++i) {
        const Binding& b = p.bindings[i];
        if (b.need == Need::Dpad && !dpad) continue;
        if (b.need == Need::NoDpad && dpad) continue;
        out.push_back(b);
    }
    return out;
}

inline bool UsesDpad(const Profile& p) {
    for (int i = 0; i < p.count; ++i) {
        if (p.bindings[i].need != Need::Always) return true;
    }
    return false;
}

// 0 left, 1 right, -1 neither.
inline int HandOf(const char* path) {
    if (std::strncmp(path, "/user/hand/left/", 16) == 0) return 0;
    if (std::strncmp(path, "/user/hand/right/", 17) == 0) return 1;
    return -1;
}

inline const Fallback* FindFallback(const char* profile, Act act, bool dpad) {
    for (const Fallback& f : kFallbacks) {
        if (f.act == act && std::strcmp(f.profile, profile) == 0 && (!f.dpadOnly || !dpad)) {
            return &f;
        }
    }
    return nullptr;
}

// Whether every hand the mod reads the action on has a binding.
inline bool Bound(const std::vector<Binding>& sel, Act act) {
    bool hand[2] = {false, false};
    for (const Binding& b : sel) {
        if (b.act != act) continue;
        const int h = HandOf(b.path);
        if (h >= 0) hand[h] = true;
    }
    const int need = ReadHand(act);
    return need == 2 ? (hand[0] && hand[1]) : hand[need];
}

// The profile's name for the log ("Steam Frame"); the path itself when not in the table.
inline const char* NameOf(const std::string& path) {
    for (const Profile& p : kProfiles) {
        if (path == p.path) return p.name;
    }
    if (path == "none") return "no controller";
    return "not in the mod's table: the runtime remaps";
}

// --- The switch ---------------------------------------------------------------------------------

struct Settings {
    bool there = false;
    bool touchOnly = false;
};

inline Settings Parse(bool there, const std::string& text) {
    Settings s;
    s.there = there;
    std::string w;
    for (char c : text) {
        if (c == '#') break;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!w.empty()) break;
            continue;
        }
        w += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    s.touchOnly = w == "touch" || w == "touch_only" || w == "oculus";
    return s;
}

}  // namespace tsv::bindings
