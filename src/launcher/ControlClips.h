#pragma once

// The Controls page's clips: a short looping GIF of each action above its name, as the
// README's clips (a GIF with a sentence under it). Pure math and names, no Windows code, so
// tests/controls_guide_selftest.cpp checks it; Launcher.cpp decodes and draws the GIFs with
// GDI+.
//
// Where the clips are: TsushimaVR\clips\<clip>.gif beside the launcher (the release zip ships
// them there, tools/dev_release.ps1 from build\clips_controls), else in the game folder's
// TsushimaVR\clips (a launcher run from elsewhere), else build\clips_controls next to
// build\bin (a development build). The clip names are ControlsTable.h's `clip`; how they are
// made is in docs/CONTROL-CLIPS.md and tools/cut_control_clip.py.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

namespace tsv::clips {

inline constexpr const wchar_t* kClipFolder = L"TsushimaVR\\clips\\";
inline constexpr const wchar_t* kDevClipFolder = L"..\\clips_controls\\";  // from build\bin

inline std::wstring LowerPath(std::wstring s) {
    for (wchar_t& c : s) {
        c = c == L'/' ? L'\\' : static_cast<wchar_t>(std::towlower(c));
    }
    return s;
}

// The folders to look in, in order (each ends in a backslash). `exeDir` and `game` end in a
// backslash; `game` may be empty (not found yet) or the same folder.
inline std::vector<std::wstring> ClipFolders(const std::wstring& exeDir, const std::wstring& game) {
    std::vector<std::wstring> out;
    if (!exeDir.empty()) out.push_back(exeDir + kClipFolder);
    if (!game.empty() && LowerPath(game) != LowerPath(exeDir)) out.push_back(game + kClipFolder);
    if (!exeDir.empty()) out.push_back(exeDir + kDevClipFolder);
    return out;
}

// A clip's name: lower-case letters, digits and single hyphens, ending in ".gif", no folder,
// at most 40 characters (the table's names are the label's words: "draw-sword.gif").
inline bool ClipNameOk(const wchar_t* name) {
    if (!name) return false;
    const std::wstring s = name;
    const std::wstring ext = L".gif";
    if (s.size() <= ext.size() || s.size() > 40 || s.compare(s.size() - ext.size(), ext.size(), ext) != 0) {
        return false;
    }
    const std::wstring stem = s.substr(0, s.size() - ext.size());
    if (stem.front() == L'-' || stem.back() == L'-') return false;
    for (size_t i = 0; i < stem.size(); ++i) {
        const wchar_t c = stem[i];
        const bool ok = (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'-';
        if (!ok || (c == L'-' && i > 0 && stem[i - 1] == L'-')) return false;
    }
    return true;
}

// --- Frame delays ---------------------------------------------------------------------------
//
// GDI+ gives a GIF's delays as PropertyTagFrameDelay: one 32-bit little-endian number per frame,
// in hundredths of a second. As browsers do, a delay under 2/100 s is 1/10 s (some encoders
// write 0 for "as fast as possible"). A frame with no number gets the last one, or 1/10 s.
inline constexpr int kDefaultDelayMs = 100;

inline std::vector<int> FrameDelaysMs(const void* value, size_t bytes, int frames) {
    std::vector<int> out;
    if (frames <= 0) return out;
    out.reserve(static_cast<size_t>(frames));
    const auto* p = static_cast<const uint8_t*>(value);
    int last = kDefaultDelayMs;
    for (int i = 0; i < frames; ++i) {
        const size_t at = static_cast<size_t>(i) * 4;
        if (p && at + 4 <= bytes) {
            const uint32_t v = static_cast<uint32_t>(p[at]) | (static_cast<uint32_t>(p[at + 1]) << 8) |
                               (static_cast<uint32_t>(p[at + 2]) << 16) | (static_cast<uint32_t>(p[at + 3]) << 24);
            const int ms = v < 2 ? kDefaultDelayMs : static_cast<int>(std::min<uint32_t>(v, 6000) * 10);
            last = ms;
        }
        out.push_back(last);
    }
    return out;
}

// Playback: the frame shown and when the next one is due (milliseconds on any clock that only
// goes forward). Step moves on as many frames as are due; after a long stall (the page hidden,
// a slow paint) it does not race through the missed frames but carries on from now.
struct Playback {
    int frame = 0;
    uint64_t due = 0;  // 0: not started
};

// True when the frame changed.
inline bool Step(Playback& p, const std::vector<int>& delays, uint64_t now) {
    if (delays.size() < 2) return false;
    const int count = static_cast<int>(delays.size());
    p.frame = std::clamp(p.frame, 0, count - 1);
    if (p.due == 0) {
        p.due = now + static_cast<uint64_t>(delays[static_cast<size_t>(p.frame)]);
        return false;
    }
    if (now < p.due) return false;
    uint64_t loop = 0;
    for (int d : delays) loop += static_cast<uint64_t>(d);
    if (now - p.due > loop) {  // stalled: the next frame, timed from now
        p.frame = (p.frame + 1) % count;
        p.due = now + static_cast<uint64_t>(delays[static_cast<size_t>(p.frame)]);
        return true;
    }
    while (now >= p.due) {
        p.frame = (p.frame + 1) % count;
        p.due += static_cast<uint64_t>(delays[static_cast<size_t>(p.frame)]);
    }
    return true;
}

// --- The card grid --------------------------------------------------------------------------
//
// Cards as wide as fit `minCard` (all in pixels, already scaled for the DPI), the clip on top
// at 16:9 (the recordings' shape: 240 x 135), the name and the gesture under it.
// Under the clip's box, a strip (`artHeight`) for the controller picture (ControlArt.h).
struct Grid {
    int columns = 1;
    int cardWidth = 0;
    int clipHeight = 0;
    int artHeight = 0;
    int cardHeight = 0;
    int gap = 0;
    int mediaHeight() const { return clipHeight + artHeight; }
};

inline Grid CardGrid(int width, int minCard, int gap, int textHeight, int artHeight = 0) {
    Grid g;
    g.gap = std::max(0, gap);
    width = std::max(1, width);
    minCard = std::max(1, minCard);
    g.columns = std::max(1, (width + g.gap) / (minCard + g.gap));
    g.cardWidth = std::max(1, (width - (g.columns - 1) * g.gap) / g.columns);
    g.clipHeight = g.cardWidth * 9 / 16;
    g.artHeight = std::max(0, artHeight);
    g.cardHeight = g.clipHeight + g.artHeight + std::max(0, textHeight);
    return g;
}

struct Place {
    int x = 0, y = 0, w = 0, h = 0;
};

// The places of a tab's items in order: a heading (true) across the whole width on a row of
// its own, the cards (false) left to right and then down. `top` is where the first item goes;
// *height is the content's height (to the last row's bottom).
inline std::vector<Place> PlaceItems(const Grid& g, const std::vector<bool>& heading, int headingHeight,
                                     int* height, int top = 0) {
    std::vector<Place> out;
    out.reserve(heading.size());
    const int width = g.columns * g.cardWidth + (g.columns - 1) * g.gap;
    int y = top, column = 0;
    bool open = false;  // a row of cards that has started
    for (const bool h : heading) {
        if (h) {
            if (open) y += g.cardHeight + g.gap;
            open = false;
            column = 0;
            out.push_back({0, y, width, headingHeight});
            y += headingHeight;
            continue;
        }
        if (column == g.columns) {
            y += g.cardHeight + g.gap;
            column = 0;
        }
        out.push_back({column * (g.cardWidth + g.gap), y, g.cardWidth, g.cardHeight});
        open = true;
        ++column;
    }
    if (open) y += g.cardHeight;
    if (height) *height = y;
    return out;
}

// The clip, as large as fits in the box without changing its shape, centred.
inline Place Fit(int imageW, int imageH, const Place& box) {
    if (imageW <= 0 || imageH <= 0 || box.w <= 0 || box.h <= 0) return box;
    int w = box.w, h = static_cast<int>(static_cast<int64_t>(box.w) * imageH / imageW);
    if (h > box.h) {
        h = box.h;
        w = static_cast<int>(static_cast<int64_t>(box.h) * imageW / imageH);
    }
    return {box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
}

// The clip at its own size, centred (sharp: one pixel of the GIF is one of the screen, or
// `scale` whole screen pixels, the display's scale rounded, as long as that fits); made
// smaller, keeping its shape, only when even its own size does not fit.
inline Place Native(int imageW, int imageH, const Place& box, int scale = 1) {
    if (imageW <= 0 || imageH <= 0 || box.w <= 0 || box.h <= 0) return box;
    for (int s = std::max(1, scale); s >= 1; --s) {
        const int w = imageW * s, h = imageH * s;
        if (w <= box.w && h <= box.h) return {box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
    }
    return Fit(imageW, imageH, box);
}

// A card's top (`box`, the grid's mediaHeight tall): with a clip (imageW x imageH), the clip
// in the clip's box (its first `clipHeight` rows) and the controller picture in the strip
// under it; without (imageW 0), the picture in the whole box, larger.
struct Media {
    bool clip = false;
    Place clipAt;  // where the clip is drawn
    Place art;     // where the picture is drawn
};

inline Media LayOutMedia(const Place& box, int clipHeight, int imageW, int imageH, int scale = 1) {
    Media m;
    clipHeight = std::clamp(clipHeight, 0, box.h);
    if (imageW > 0 && imageH > 0 && clipHeight > 0) {
        m.clip = true;
        m.clipAt = Native(imageW, imageH, {box.x, box.y, box.w, clipHeight}, scale);
        m.art = {box.x, box.y + clipHeight, box.w, box.h - clipHeight};
    } else {
        m.art = box;
    }
    return m;
}

}  // namespace tsv::clips
