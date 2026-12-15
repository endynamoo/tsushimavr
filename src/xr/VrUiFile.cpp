#include "xr/VrUiFile.h"

#include <windows.h>

#include <mutex>

#include "common/Log.h"
#include "core/SwitchFiles.h"

namespace tsv::vrui {
namespace {

std::mutex g_lock;
Settings g_settings;
bool g_read = false;
bool g_lastThere = false;
FILETIME g_lastWrite{};
uint64_t g_lastCheck = 0;

}  // namespace

Settings Current(const std::wstring& dir) {
    std::lock_guard lock(g_lock);
    if (dir.empty()) return g_settings;
    const uint64_t now = GetTickCount64();
    if (g_read && now - g_lastCheck < 1000) return g_settings;
    g_lastCheck = now;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = GetFileAttributesExW((dir + kSwitchFile).c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    if (g_read && there == g_lastThere && CompareFileTime(&stamp, &g_lastWrite) == 0) return g_settings;
    g_read = true;
    g_lastThere = there;
    g_lastWrite = stamp;
    bool on = false;
    const std::string text = switches::SwitchText(dir, kSwitchFile, &on);
    g_settings = Parse(on, text);
    const Settings& v = g_settings;
    if (Active(v)) {
        Log("vr ui: vr_ui.txt ON: HUD image %s; wrist %s (glance %.0f deg, the HUD's health and Resolve %s, cut at "
            "v %.2f); controls guide %.2f m; in-game menu glide %.2f s; subtitles %s (%.0f deg under the horizon, "
            "dead zone %.0f deg); prompt line %s%s",
            v.sharpHud ? "sharp (the game's size, mips)" : "as before", v.wrist ? "shown on a glance" : "not used",
            v.wristGlance, v.wristHidesHud ? "cut from the HUD" : "kept on the HUD", v.wristCut, v.guideDistance,
            v.menuGlide, v.subtitlesOwn ? "on a quad of their own" : "in the HUD's bottom row", -v.subtitlePitch,
            v.subtitleTurn, v.vrPrompts ? "in the mod's VR words" : "the game's (pad glyphs)",
            v.understood ? "" : "; some words not understood (see docs/MOD-SETTINGS.md)");
    } else {
        Log("vr ui: vr_ui.txt %s: the guide at %.2f m, the menu jumps, no wrist, the game's prompt line (as before)",
            there ? "says off" : "not there", kOldGuideDistance);
    }
    return g_settings;
}

}  // namespace tsv::vrui
