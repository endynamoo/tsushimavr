#pragma once

// The Graphics page's experimental Headset and Scale (the owner, 2026-12-12: "Add launcher
// options to change headsets and resolutions to match them at different settings and
// increments so people can tune it if they want just mark them as experimental"). A PSVR2
// tester found the picture very blurry ("looks like 200p"): the game drew 2560 x 1440 for an
// eye of 2000 x 2040 panels (build/housekeeping/captures/PSVR2-TESTER-ISSUES-2026-12-12.md).
//
// Headset: Auto, or a headset whose per-eye panel the game draws at. Scale: 50% to 200% in 10%
// steps, per side, on top of either. Auto is the runtime's own recommended eye size (the owner,
// 2026-12-12: "make sure that the resolution that we're setting in the launcher is coming through
// when it gets to the headset in windowed mode"): resolution.txt `eye` (or `eye <pct>` with a
// Scale), which the mod reads from the live runtime. A preset is `size <w> <h>`. Both go to the
// game's swapchain and its display and render size (render/HeadsetResolutionGame.cpp); the
// launcher always runs the game in Window (LauncherCore.h GraphicsValues), so the size never
// follows the monitor. With no resolution.txt the launcher writes Auto's `eye` at Play; an old
// `off` is shown as the file's own until the player picks. The game draws one eye's picture at a
// time, so this size is per eye.
//
// The panels are render/HeadsetResolution.h's kHeadsets, from the makers' published specs
// (the `source` of each row there; docs/HEADSET-RESOLUTION.md and docs/UPSCALE.md list them).
//
// No Windows code here: tests/launcher_selftest.cpp tests it.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>

#include "render/HeadsetResolution.h"

namespace tsv::launcher::headsetpick {

// One entry of the Headset list. `table`: its row in headsetres::kHeadsets, -1 for Auto.
// `key`: the word in resolution.txt's launcher comment (stays the same if the label changes).
struct Preset {
    const wchar_t* label;
    const char* key;
    int table;
};

// The list's order. Pico 4 and 4 Ultra share a panel (2160 x 2160), so one entry.
inline constexpr Preset kPresets[] = {
    {L"Auto (the headset's own eye size)", "auto", -1},
    {L"Meta Quest 2 (1832 x 1920)", "quest2", 0},
    {L"Meta Quest 3 (2064 x 2208)", "quest3", 1},
    {L"Meta Quest 3S (1832 x 1920)", "quest3s", 2},
    {L"Meta Quest Pro (1800 x 1920)", "questpro", 3},
    {L"PlayStation VR2 (2000 x 2040)", "psvr2", 10},
    {L"Valve Index (1440 x 1600)", "index", 6},
    {L"Pico 4 / 4 Ultra (2160 x 2160)", "pico4", 5},
    {L"Pimax Crystal Light (2880 x 2880)", "crystallight", 12},
    {L"Bigscreen Beyond 2 (2560 x 2560)", "beyond2", 9},
    {L"HP Reverb G2 (2160 x 2160)", "reverbg2", 8},
    {L"HTC Vive Pro 2 (2448 x 2448)", "vivepro2", 7},
};
inline constexpr int kPresetCount = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));
inline constexpr int kAuto = 0;

// The Scale list: 50% to 200% per side, in steps of 10.
inline constexpr int kScaleMin = 50, kScaleMax = 200, kScaleStep = 10, kScaleDefault = 100;
inline constexpr int kScaleCount = (kScaleMax - kScaleMin) / kScaleStep + 1;

inline int ScalePercent(int index) {
    if (index < 0) index = 0;
    if (index >= kScaleCount) index = kScaleCount - 1;
    return kScaleMin + index * kScaleStep;
}

// The list's entry for a percent, or -1 when it is not one of the steps.
inline int ScaleIndex(int percent) {
    if (percent < kScaleMin || percent > kScaleMax || (percent - kScaleMin) % kScaleStep != 0) return -1;
    return (percent - kScaleMin) / kScaleStep;
}

// The preset of this key, or -1.
inline int PresetIndex(const std::string& key) {
    for (int i = 0; i < kPresetCount; ++i) {
        if (key == kPresets[i].key) return i;
    }
    return -1;
}

struct Pick {
    int preset = kAuto;
    int percent = kScaleDefault;
    bool Default() const { return preset == kAuto && percent == kScaleDefault; }
};

// The size the game draws each eye at for this pick. `eyeW` x `eyeH`: the runtime's recommended
// eye size at the last start (tsushimavr_headset.txt), 0 when not known yet. A preset is its panel
// times the scale per side; Auto the eye size times the scale (as the mod works out `eye <pct>`,
// headsetres::TargetSize); both into the mod's limits and rounded to 8 (headsetres::Fit).
inline headsetres::Size PerEyeSize(const Pick& p, uint32_t eyeW, uint32_t eyeH) {
    const double k = p.percent / 100.0;
    if (p.preset > kAuto && p.preset < kPresetCount) {
        const headsetres::Headset& h = headsetres::kHeadsets[kPresets[p.preset].table];
        return headsetres::Fit(h.panelW * k, h.panelH * k);
    }
    if (!eyeW || !eyeH) return {};
    return headsetres::Fit(eyeW * k, eyeH * k);
}

// "2688 x 2880 per eye: the headset's own eye size", "2200 x 2248 per eye, 0.64x the pixels of
// the headset's own 2688 x 2880".
inline std::wstring Readout(const Pick& p, uint32_t eyeW, uint32_t eyeH) {
    const headsetres::Size s = PerEyeSize(p, eyeW, eyeH);
    wchar_t text[220];
    if (!s.Valid()) {
        std::swprintf(text, 220, L"The headset's own eye size x %d%% (known after one start with the headset).",
                      p.percent);
        return text;
    }
    if (p.Default()) {
        std::swprintf(text, 220, L"%u x %u per eye: the headset's own eye size, in Window.", s.width, s.height);
        return text;
    }
    const double cost = eyeW && eyeH ? static_cast<double>(s.width) * s.height / (static_cast<double>(eyeW) * eyeH)
                                     : 0.0;
    if (cost > 0.0) {
        std::swprintf(text, 220, L"%u x %u per eye, %.2fx the pixels of the headset's own %u x %u.", s.width, s.height,
                      cost, eyeW, eyeH);
    } else {
        std::swprintf(text, 220, L"%u x %u per eye.", s.width, s.height);
    }
    return text;
}

// The comment line that names the pick, so the launcher shows it again: "# launcher-pick psvr2 110".
inline constexpr const char* kCommentWord = "# launcher-pick";

// resolution.txt's text for a pick: a comment line for the launcher, a comment for the player,
// and the setting: Auto `eye` (100%) or `eye <pct>`, a preset `size <w> <h>` (empty when the
// preset's size cannot be worked out).
inline std::string FileText(const Pick& p) {
    char setting[64];
    if (p.preset == kAuto) {
        if (p.percent == kScaleDefault) {
            std::snprintf(setting, sizeof(setting), "eye");
        } else {
            std::snprintf(setting, sizeof(setting), "eye %d", p.percent);
        }
    } else {
        const headsetres::Size s = PerEyeSize(p, 0, 0);
        if (!s.Valid()) return {};
        std::snprintf(setting, sizeof(setting), "size %u %u", s.width, s.height);
    }
    char text[256];
    std::snprintf(text, sizeof(text),
                  "%s %s %d\n# Written by the launcher's experimental Headset and Scale (Graphics page).\n%s\n",
                  kCommentWord, kPresets[p.preset].key, p.percent, setting);
    return text;
}

// What resolution.txt holds, for the two lists.
struct Read {
    Pick pick;
    // No file: Auto, which the launcher writes at Play (`eye`).
    bool missing = false;
    // Other: the file holds a setting that is not the launcher's pick (written by hand, an old
    // `off`, or a pick whose size no longer matches): the lists say so and leave it until changed.
    bool other = false;
    std::string words;  // the file's setting, canonical ("size 1544 1656"), when other
    // An older launcher's Auto at a scale (`size` from the game's 16:9 size): the pick stands,
    // and the launcher writes it again as `eye <pct>`.
    bool stale = false;
};

// `exists`: whether resolution.txt is there.
inline Read ReadFile(bool exists, const std::string& text) {
    Read r;
    if (!exists) {
        r.missing = true;
        return r;
    }
    const headsetres::Settings s = headsetres::Parse(text);
    // `eye` or `eye <pct>` at one of the Scale's steps: Auto (by the launcher or by hand).
    if (s.understood && s.mode == headsetres::Mode::Eye) {
        const int percent = static_cast<int>(std::lround(s.percent));
        if (std::fabs(s.percent - static_cast<float>(percent)) < 0.01f && ScaleIndex(percent) >= 0) {
            r.pick = Pick{kAuto, percent};
            return r;
        }
    }
    std::istringstream in(text);
    std::string line;
    const std::string word = kCommentWord;
    while (s.understood && s.mode == headsetres::Mode::Size && std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, word.size(), word) != 0) continue;
        std::istringstream rest(line.substr(word.size()));
        std::string key;
        int percent = 0;
        if (!(rest >> key >> percent)) break;
        Pick p;
        p.preset = PresetIndex(key);
        p.percent = percent;
        if (p.preset < 0 || ScaleIndex(percent) < 0) break;
        if (p.preset == kAuto) {
            r.pick = p;
            r.stale = true;
            return r;
        }
        const headsetres::Size want = PerEyeSize(p, 0, 0);
        if (want.width == s.width && want.height == s.height) {
            r.pick = p;
            return r;
        }
        break;
    }
    r.other = true;
    if (!s.understood) {
        r.words = "not understood";
    } else if (s.mode == headsetres::Mode::Scale || s.mode == headsetres::Mode::Eye) {
        char t[32];
        std::snprintf(t, sizeof(t), "%s %g", headsetres::ModeName(s.mode), static_cast<double>(s.percent));
        r.words = t;
    } else if (s.mode == headsetres::Mode::Size) {
        char t[48];
        std::snprintf(t, sizeof(t), "size %u %u", s.width, s.height);
        r.words = t;
    } else {
        r.words = headsetres::ModeName(s.mode);
    }
    return r;
}

// The note under the lists (the owner's words, 2026-12-12).
inline const wchar_t* Note() {
    return L"Experimental. Higher is sharper but slower. If the picture is blurry, try your headset's preset or "
           L"raise the scale.";
}

}  // namespace tsv::launcher::headsetpick
