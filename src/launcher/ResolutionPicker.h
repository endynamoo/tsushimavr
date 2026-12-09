#pragma once

// The Graphics page's Resolution list (docs/HEADSET-RESOLUTION.md, "The launcher's Resolution
// list"): after the Headset list, the sizes to draw the game at for that headset, in its eye's
// shape, and resolution.txt's words for each. The player's own setting: picking one writes
// resolution.txt at once (the launcher still never rewrites it on Play).
//
// The data is render/HeadsetResolution.h's kHeadsets table: each headset's per-eye panel (its
// shape) and its `steps` (the percents per side in its list). A headset the mod found at the
// last start (tsushimavr_headset.txt) uses its live eye and fields instead of the panel, so the
// sizes are the ones `scale <pct>` would draw, written exactly as `size <w> <h>`. "Other
// headset" (unknown to the table, never started) gets `scale <pct>` words: the mod works out
// the size from the headset's own eye at the start.
//
// No Windows code here: tests/launcher_selftest.cpp tests it.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "render/HeadsetResolution.h"

namespace tsv::launcher {

// The cost is shown against 2560 x 1440, the launcher's VR size (docs/HEADSET-RESOLUTION.md).
inline constexpr uint32_t kCostBaseW = 2560, kCostBaseH = 1440;

// The list for a headset the table does not know.
inline constexpr uint8_t kOtherSteps[headsetres::kMaxSteps] = {50, 67, 75, 85, 100};

// What the Headset list's entry `pick` is: the one found at the last start (first, when there
// is one), a table headset, or "Other headset" (last).
struct HeadsetPickInfo {
    enum class Kind { Found, Table, Other } kind = Kind::Other;
    int table = -1;  // kHeadsets index (Found: the table's of the same name, or -1)
};

inline HeadsetPickInfo PickInfo(const headsetres::Known& known, int pick) {
    HeadsetPickInfo info;
    const bool found = known.Valid();
    if (found && pick == 0) {
        info.kind = HeadsetPickInfo::Kind::Found;
        info.table = headsetres::FindHeadset(known.system);
        return info;
    }
    const int index = found ? pick - 1 : pick;
    if (index >= 0 && index < headsetres::kHeadsetCount) {
        info.kind = HeadsetPickInfo::Kind::Table;
        info.table = index;
    }
    return info;
}

// The Headset list's last entry.
inline const wchar_t* OtherHeadsetName() { return L"Other headset (sizes from its eye at the start)"; }

struct ResolutionEntry {
    std::wstring label;
    std::string words;            // resolution.txt's line (no newline)
    uint32_t width = 0, height = 0;  // 0: worked out by the mod at the start
};

// "1.47x the pixels, ~68% fps": the pixels against 2560 x 1440, and the frame rate that a
// game limited by its graphics card would roughly get (it goes with 1 / pixels).
inline std::wstring CostText(uint32_t w, uint32_t h) {
    if (!w || !h) return L"cost set at the start";
    const double cost = static_cast<double>(w) * h / (static_cast<double>(kCostBaseW) * kCostBaseH);
    wchar_t text[96];
    std::swprintf(text, 96, L"%.2fx the pixels, ~%.0f%% fps", cost, 100.0 / cost);
    return text;
}

// `experimental`: an eye-shaped size. Bout 246 (2026-12-09): with `eye` the swapchain was
// 2688 x 2880 but the game kept drawing 2560 x 1440 into its top-left corner (the view off
// centre), so until the mod makes the game's own render size follow, every eye-shaped entry
// says EXPERIMENTAL and Desktop 16:9 (no file) stays the default.
inline std::wstring SizeLabel(const wchar_t* name, uint32_t w, uint32_t h, bool experimental = true) {
    wchar_t text[220];
    const wchar_t* tag = experimental ? L"EXPERIMENTAL " : L"";
    if (w && h) {
        std::swprintf(text, 220, L"%ls%ls: %u x %u, %ls", tag, name, w, h, CostText(w, h).c_str());
    } else {
        std::swprintf(text, 220, L"%ls%ls (size from the headset at the start)", tag, name);
    }
    return text;
}

// The canonical words for parsed settings ("size 1544 1656", "scale 75"), or empty when the
// text was not understood.
inline std::string ResolutionWords(const headsetres::Settings& s) {
    if (!s.understood) return {};
    char text[64];
    switch (s.mode) {
        case headsetres::Mode::Scale:
            std::snprintf(text, sizeof(text), "scale %g", static_cast<double>(s.percent));
            return text;
        case headsetres::Mode::Size:
            std::snprintf(text, sizeof(text), "size %u %u", s.width, s.height);
            return text;
        default:
            return headsetres::ModeName(s.mode);
    }
}

// The Resolution list for the Headset list's entry `pick`, with the game's own (16:9) size
// gameW x gameH: Desktop 16:9, Match, each step of the headset's list, and (for a found or
// unknown headset) the runtime's own eye size.
inline std::vector<ResolutionEntry> ResolutionEntries(const headsetres::Known& known, int pick, uint32_t gameW,
                                                      uint32_t gameH) {
    using namespace headsetres;
    const HeadsetPickInfo info = PickInfo(known, pick);
    Eye eye;
    Cover need;
    const uint8_t* steps = kOtherSteps;
    if (info.kind == HeadsetPickInfo::Kind::Found) {
        eye = known.eyes[0];
        need = CoverOf(known.eyes[0], known.eyes[1]);
        if (info.table >= 0) steps = kHeadsets[info.table].steps;
    } else if (info.kind == HeadsetPickInfo::Kind::Table) {
        const Headset& h = kHeadsets[info.table];
        eye.width = h.panelW;  // no fields: the panel's shape and pixels
        eye.height = h.panelH;
        steps = h.steps;
    }
    std::vector<ResolutionEntry> list;
    list.push_back({SizeLabel(L"Desktop 16:9 (default)", gameW, gameH, false), "off", gameW, gameH});
    headsetres::Settings match;
    match.mode = Mode::Match;
    const Target m = TargetSize(match, eye, need, gameW, gameH);
    list.push_back({SizeLabel(L"Match (same cost as 16:9)", m.size.width, m.size.height), "match", m.size.width,
                    m.size.height});
    for (int i = 0; i < kMaxSteps && steps[i]; ++i) {
        wchar_t name[48];
        std::swprintf(name, 48, L"%u%%%ls", steps[i], steps[i] == 100 ? L" (native)" : L"");
        headsetres::Settings s;
        s.mode = Mode::Scale;
        s.percent = steps[i];
        if (eye.HasSize()) {
            const Target t = TargetSize(s, eye, need, gameW, gameH);
            char words[64];
            std::snprintf(words, sizeof(words), "size %u %u", t.size.width, t.size.height);
            list.push_back({SizeLabel(name, t.size.width, t.size.height), words, t.size.width, t.size.height});
        } else {
            list.push_back({SizeLabel(name, 0, 0), ResolutionWords(s), 0, 0});
        }
    }
    if (info.kind != HeadsetPickInfo::Kind::Table) {
        const Size e = eye.HasSize() ? Fit(eye.width, eye.height) : Size{};
        list.push_back({SizeLabel(L"The runtime's eye size", e.width, e.height), "eye", e.width, e.height});
    }
    return list;
}

// The entry that resolution.txt's text selects, or -1 (the launcher then shows the file's own).
inline int FindResolutionEntry(const std::vector<ResolutionEntry>& list, const std::string& text) {
    const std::string words = ResolutionWords(headsetres::Parse(text));
    if (words.empty()) return -1;
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].words == words) return static_cast<int>(i);
    }
    return -1;
}

// resolution.txt's new text: `words` in place of its setting line, keeping the player's other
// words (comment lines, and a `# note` after the setting); any further setting line is dropped,
// since the mod reads one.
inline std::string ResolutionFileText(const std::string& old, const std::string& words) {
    std::istringstream in(old);
    std::string line, text;
    bool placed = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t hash = line.find('#');
        const std::string before = line.substr(0, hash);
        const bool setting = before.find_first_not_of(" \t") != std::string::npos;
        if (!setting) {
            text += line + "\n";
            continue;
        }
        if (placed) continue;
        placed = true;
        text += words;
        if (hash != std::string::npos) text += "  " + line.substr(hash);
        text += "\n";
    }
    if (!placed) text += words + "\n";
    return text;
}

}  // namespace tsv::launcher
