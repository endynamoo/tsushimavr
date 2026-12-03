#pragma once

// The launcher's own rules: which settings there are, how their files are read and
// written, how the game is found through Steam, what each OpenXR runtime is called, and
// which of the game's graphics settings a profile writes. No Windows code here, so it can
// be tested on its own (launcher_selftest).
//
// Every setting here is one of the mod's files in the game folder (docs/LAUNCHER-SETTINGS.md).

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace tsv::launcher {

enum class Tab { Sword, Combat, Hands, Body, Movement, Picture, Count };

inline const wchar_t* TabName(Tab tab) {
    switch (tab) {
        case Tab::Sword: return L"Sword";
        case Tab::Combat: return L"Combat";
        case Tab::Hands: return L"Hands";
        case Tab::Body: return L"Body";
        case Tab::Movement: return L"Movement";
        case Tab::Picture: return L"Picture";
        default: return L"";
    }
}

enum class Kind {
    On,       // the file turns it on
    Off,      // the file (no_...) turns it off
    Numbers,  // the file holds one or two numbers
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
    // An On file's text when the launcher makes it: the tested numbers (more_attackers.txt).
    // A file that is already there keeps the player's own.
    const char* content = nullptr;
};

// The order is the order on the screen.
inline const std::vector<Setting>& Settings() {
    static const std::vector<Setting> all = {
        // Sword and scabbard
        {Tab::Sword, L"no_sword_draw.txt", Kind::Off, L"Draw, put away and drop the katana by hand", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"realistic_grab.txt", Kind::On, L"Realistic grab (within 45 cm) instead of force pull", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"force_pull_speed.txt", Kind::Numbers, L"Force pull speed (cm/s)", 1, {290.0f}, {20.0f}, {1000.0f}, Rule::None, false, false},
        {Tab::Sword, L"sword_weight.txt", Kind::Numbers, L"Blade weight (0 is off, 1 is normal)", 1, {1.0f}, {0.0f}, {2.0f}, Rule::None, false, false},
        {Tab::Sword, L"no_ground_rays.txt", Kind::Off, L"Dropped items lie along the ground", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"no_blade_stick.txt", Kind::Off, L"The katana can stick in the ground", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"physical_sword.txt", Kind::On, L"The drawn katana stops at solid things", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Sword, L"no_highlight.txt", Kind::Off, L"Highlight on the scabbard", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Sword, L"no_sword_hold.txt", Kind::Off, L"Keep the sword in the moved hand", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Sword, L"no_sword_turn.txt", Kind::Off, L"Turn the sword and scabbard half way", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Sword, L"sword_curve.txt", Kind::Numbers, L"Blade curve: radius, and where it is level (cm)", 2, {600.0f, 16.0f}, {-10000.0f, -50.0f}, {10000.0f, 100.0f}, Rule::Curve, true, false},
        // Combat
        {Tab::Combat, L"real_hits.txt", Kind::On, L"Real swings of the katana hit enemies", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"physical_blocks.txt", Kind::On, L"Block and parry with the real blade", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"game_parry.txt", Kind::On, L"The blade makes the game's own blocks and parries (it presses LB)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"damage_by_hit.txt", Kind::On, L"Damage by how hard and where a swing hits", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"finishers.txt", Kind::On, L"Killing swings become the game's finishers and executions", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"combat_pace.txt", Kind::On, L"Keep Jin's own pace in a fight", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"animal_hits.txt", Kind::On, L"Real cuts and stabs hit animals", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"arrow_deflect.txt", Kind::On, L"Swat arrows away with the blade", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"no_block_effects.txt", Kind::Off, L"Sparks and a push when the blade blocks", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Combat, L"sparks.txt", Kind::On, L"Sparks where the blade meets something solid", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"recoil.txt", Kind::On, L"Blocks push the blade and hand back by the enemy's weapon", 0, {}, {}, {}, Rule::None, true, true},
        // Owner, 2026-12-03: six melee enemies may swing at once (the game's cap is 1), and the
        // third number (archers with melee) stays off: an arrow wave holds every melee enemy back.
        {Tab::Combat, L"more_attackers.txt", Kind::On, L"More enemies attack at once (up to 6 swinging together, melee budget 8, up to 6 archers)", 0, {}, {}, {}, Rule::None, false, true, "8 8 0 1 8 3 6 1\n"},
        {Tab::Combat, L"more_enemies.txt", Kind::On, L"More enemies in the open world", 0, {}, {}, {}, Rule::None, false, true, "16 8 4\n"},
        {Tab::Combat, L"vr_bow.txt", Kind::On, L"VR archery: draw the bow with the hands, aim along them", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"infinite_arrows.txt", Kind::On, L"Arrows and other ammunition are never used up", 0, {}, {}, {}, Rule::None, false, true, "all\n"},
        // Enemies and VR swings (2026-12-03; on by default: the owner's tailored setup).
        {Tab::Combat, L"fake_attack.txt", Kind::On, L"Enemies react to VR swings as to Jin's own attacks", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"fake_guard.txt", Kind::On, L"Enemies take VR swings in their paired reactions (guard, stagger)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"fake_events.txt", Kind::On, L"Enemies answer the end of each VR swing (they may raise their guard)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Combat, L"enemy_dodge.txt", Kind::On, L"Enemies use their own evades against VR swings: chance, cooldown (ms), rule type", 0, {}, {}, {}, Rule::None, true, true, "1 1200 1\n"},
        {Tab::Combat, L"window_sparks.txt", Kind::On, L"Sparks in the game's window too (for recordings)", 0, {}, {}, {}, Rule::None, true, false},
        // Hands
        {Tab::Hands, L"anchors.txt", Kind::On, L"Hands use the game's grips on the hilt and scabbard", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"hand_touch.txt", Kind::On, L"Hands stop at solid things", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"self_touch.txt", Kind::On, L"Empty hands stop at Jin's body, each other and the sword", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"open_hand.txt", Kind::On, L"Empty hands are open", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"fingers.txt", Kind::On, L"Fingers get ready for surfaces", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"torso_gadgets.txt", Kind::On, L"Take the healing gourd, kunai, sticky and smoke bombs from Jin's body with the grips", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Hands, L"no_touch_haptics.txt", Kind::Off, L"Controllers buzz when a hand touches something", 0, {}, {}, {}, Rule::None, false, false},
        // Body
        {Tab::Body, L"no_jin_arms.txt", Kind::Off, L"Jin's arms follow yours", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_body_follow.txt", Kind::Off, L"His chest and spine follow", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_leg_follow.txt", Kind::Off, L"His legs follow", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_body_turn.txt", Kind::Off, L"His body turns with you", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_walk_turn.txt", Kind::Off, L"He turns toward where you walk", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"no_reach_buffer.txt", Kind::Off, L"His arms can stretch a little", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Body, L"show_head.txt", Kind::On, L"Show his head", 0, {}, {}, {}, Rule::None, true, false},
        {Tab::Body, L"eye_offset.txt", Kind::Numbers, L"Eyes from the head joint: forward, up (cm)", 2, {0.0f, 8.0f}, {-50.0f, -50.0f}, {50.0f, 50.0f}, Rule::None, true, false},
        {Tab::Body, L"hand_offset.txt", Kind::Numbers, L"Controller to wrist: length, depth (cm)", 2, {2.0f, 3.0f}, {-30.0f, -30.0f}, {30.0f, 30.0f}, Rule::None, true, false},
        {Tab::Body, L"elbow_lift.txt", Kind::Numbers, L"Wrist bend that starts and ends the elbow lift (deg)", 2, {25.0f, 80.0f}, {0.0f, 0.0f}, {180.0f, 180.0f}, Rule::Apart5, true, false},
        // Movement, comfort and riding
        {Tab::Movement, L"room_scale.txt", Kind::On, L"Room scale: Jin follows your real steps", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Movement, L"no_room_steps.txt", Kind::Off, L"His legs step as he follows", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_upright.txt", Kind::Off, L"Keep him upright, with auto-centre", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_riding_upright.txt", Kind::Off, L"Keep him upright on the horse", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_horse_back.txt", Kind::Off, L"Pull back on the horse to walk it backward", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"reins.txt", Kind::On, L"Hold the reins with your hands on the horse", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Movement, L"horse_sword.txt", Kind::On, L"Draw the katana by hand in the saddle", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Movement, L"dismount_draw.txt", Kind::On, L"Draw the katana by hand in the air (jumping off the horse)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Movement, L"no_climb_release.txt", Kind::Off, L"The game has his arms while climbing", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_roll_release.txt", Kind::Off, L"The game has his arms in a roll", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Movement, L"no_thatch_hop.txt", Kind::Off, L"Hop off low thatched roofs", 0, {}, {}, {}, Rule::None, false, false},
        // Picture
        {Tab::Picture, L"stereo_on.txt", Kind::On, L"Stereo in matched pairs (needs twice the headset's rate)", 0, {}, {}, {}, Rule::None, false, true},
        {Tab::Picture, L"hud.txt", Kind::On, L"The HUD's edges on a panel in front of you (follows the head)", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Picture, L"no_view_fill.txt", Kind::Off, L"Fill the headset's view", 0, {}, {}, {}, Rule::None, false, false},
        {Tab::Picture, L"shadow_distance.txt", Kind::Numbers, L"Sun shadow distance (times the game's own)", 1, {2.0f}, {0.5f}, {4.0f}, Rule::None, false, false},
        {Tab::Picture, L"grass_detail.txt", Kind::Numbers, L"Detailed grass distance (times the game's own)", 1, {4.0f}, {1.0f}, {4.0f}, Rule::None, false, false},
    };
    return all;
}

// What a setting is set to. For On and Off, `on` is what the player sees ticked.
struct Value {
    bool on = false;
    float numbers[2] = {};
};

inline Value Default(const Setting& s) {
    Value v;
    v.on = s.kind == Kind::Off;  // an Off file is for something that is on without it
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
    for (int i = 0; i < s.count; ++i) {
        if (v.numbers[i] != s.def[i]) {
            return true;
        }
    }
    return false;  // the defaults need no file
}

inline std::string FileText(const Setting& s, const Value& v) {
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

// --- The game's graphics settings ------------------------------------------------------

enum class Display { Borderless, Exclusive, Windowed };
enum class Quality { Keep, VeryHigh, Lighter };  // Lighter: for stereo in matched pairs

struct Profile {
    bool own = false;  // the player's own settings, from before the launcher changed them
    Display display = Display::Borderless;
    uint32_t width = 2560, height = 1440;
    uint32_t upscaler = 0;  // UpscaleMethod: 0 off, 1 DLSS, 2 FSR, 3 XeSS
    uint32_t upscale = 3;   // UpscaleQuality, in the order of the game's list (see below)
    uint32_t aa = 5;        // AA: 0 off, 1 SMAA, 2 SMAA T2x, 3 TAA, 4 DLAA, 5 FSR, 6 XeAA
    Quality quality = Quality::VeryHigh;
    bool vsync = false;
    bool frameGen = false;
    bool lensOff = true;  // depth of field, motion blur, grain, vignette, flares
};

inline const wchar_t* const kUpscalers[] = {L"Off", L"DLSS", L"FSR", L"XeSS"};
// The game's own list for each upscaler. The values were not checked in the game.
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

// What to write for a profile (not for `own`, which puts the kept values back). In VR,
// dynamic resolution and frame generation are always off: one blurs the picture in the
// headset, and the other makes frames that the mod cannot pair. On an NVIDIA card, VR also
// turns Reflex off: it is NVIDIA Streamline's, which wraps the game's swapchain and queues
// that the mod hooks, and the mod had never been run with it.
inline Values GraphicsValues(const Profile& p, bool vr, bool nvidia = false) {
    Values v;
    switch (p.display) {
        case Display::Borderless:
            v = {{L"Fullscreen", 1}, {L"ExclusiveFullscreen", 0},
                 {L"FullscreenWidth", p.width}, {L"FullscreenHeight", p.height}};
            break;
        case Display::Exclusive:
            v = {{L"Fullscreen", 1}, {L"ExclusiveFullscreen", 1},
                 {L"FullscreenWidth", p.width}, {L"FullscreenHeight", p.height}};
            break;
        case Display::Windowed:
            v = {{L"Fullscreen", 0}, {L"WindowWidth", p.width}, {L"WindowHeight", p.height},
                 {L"UserWindowWidth", p.width}, {L"UserWindowHeight", p.height},
                 {L"WindowMaximized", 0}};
            break;
    }
    v.push_back({L"VSync", vr ? 0u : (p.vsync ? 1u : 0u)});
    v.push_back({L"UpscaleMethod", p.upscaler});
    v.push_back({L"UpscaleQuality", p.upscale});
    v.push_back({L"AA", p.aa});
    const bool frameGen = !vr && p.frameGen;
    v.push_back({L"FrameGen", frameGen ? 1u : 0u});
    v.push_back({L"DLSSG", frameGen && p.upscaler == 1 ? 1u : 0u});
    if (vr) {
        v.push_back({L"DynamicResolutionTargetFPS", 0});
    }
    if (vr && nvidia) {
        v.push_back({L"ReflexMode", 0});
    }
    if (p.quality != Quality::Keep) {
        // The game's own Very High preset (tools/vr_graphics.ps1).
        const bool light = p.quality == Quality::Lighter;
        const Values preset = {
            {L"TextureQuality", 3}, {L"TextureFiltering", 3},
            {L"ShadowQuality", light ? 2u : 3u}, {L"AmbientOcclusionQuality", 2},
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
    p.display = static_cast<Display>(display);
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

}  // namespace tsv::launcher
