#pragma once

// hud_hide.txt: the game's own HUD pop-ups and corner icons hidden at their source (the owner,
// 2026-12-16: "Remove the gadget selection and the weapon style selection from the UI so it
// doesn't pop up anymore ... Same with the hit indicator ... get rid of the Resolve icons and the
// style symbol in the bottom-right corner of the HUD, and just leave the health and our banners").
// Research: docs/HUD-PERIPHERAL-CUES.md 3 and build step 2.
//
// Two parts, one file:
//   - the screens: each named HUD screen (game/GameMenu.h kScreenNames, the game's table at
//     +0x17BB800) is closed with the game's own Hide (+0x6F9220) on every image it is shown, the
//     way the bow hides its reticle (CameraProbe.cpp HideReticle). Hidden everywhere: the headset,
//     the flat window, recordings. Each opening is logged with the screen's name and what the
//     mod's pad held at that moment, so a headset run says which screen each pop-up is (the
//     probe of docs/HUD-PERIPHERAL-CUES.md 3.4 never ran);
//   - the root of the wheels (3.2): the game opens its stance wheel on a held RT and its tool
//     wheel on a held RB. The mod presses RT to mount (250 ms, Interaction.h) and RB for a
//     gadget's throw (90 ms), and the player's own right trigger reaches the game as RT (the
//     sword's trigger holds: Chi-Homura's 0.5 s). The HoldGuard below lets the game see the mod's
//     RT or RB held at most hold_rt / hold_rb ms; past that it is let up for the game until the
//     mod lets it go. A press still lands (its edge and the first frames); only the hold that
//     opens a wheel is cut. RT is never cut while LT is down (the bow: RT draws), nor while a
//     game menu is up (its tabs).
//
// Words (hud_hide.txt; `#` starts a comment; no file or an empty file: the defaults):
//   <screen> ...   the screens to hide, by name (case not minded) or number: StanceSelect 24,
//                  ToolSelect 25, HeroStanceIcon 10, HeroQuickFireIcon 9, QuickFire 4, HitMarker 11
//                  are the defaults, and the bow's and the arrow's bars (BowHudSelect 3,
//                  ArrowHudSelect 2; the owner, 2026-12-17). Naming any screen replaces the defaults; `defaults` adds them.
//                  Only the HUD's own screens (GameMenu.h IsHudScreen); others are left alone.
//   none           no screen hidden (the game's pop-ups and corner icons as before)
//   hold_rt <ms>   the longest RT the game sees from the mod (150; 0: no limit)
//   hold_rb <ms>   the same for RB (150; 0: no limit)
//   off            `none hold_rt 0 hold_rb 0`: everything as before
//
// Pure (no Windows, no game): hud_hide_selftest.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/GameMenu.h"

namespace tsv::hudhide {

inline constexpr const char* kName = "hud hide";
inline constexpr const wchar_t* kFile = L"hud_hide.txt";

// The defaults (docs/HUD-PERIPHERAL-CUES.md 8, step 2): the stance and tool wheels, the stance
// symbol at the bottom right, the tool icons, the hit marker; the bow's and arrow's bars.
inline constexpr int kDefaultScreens[] = {24, 25, 10, 9, 4, 11, 3, 2};
inline constexpr uint32_t kDefaultHoldMs = 150;
inline constexpr uint32_t kMostHoldMs = 5000;
// A screen hidden (not shown) this long: its next show is a new opening (logged).
inline constexpr uint64_t kOpeningGapMs = 500;
// The counts' line, while anything was hidden or cut.
inline constexpr uint64_t kCountEveryMs = 10000;

// The screens hud_hide.txt may name: the HUD's own, never a menu, a card or the letterbox.
inline bool Hideable(int id) { return gamemenu::IsHudScreen(id) && id != 14 && id != 15; }

struct Settings {
    bool hide[gamemenu::kScreenCount] = {};
    uint32_t holdRtMs = kDefaultHoldMs;
    uint32_t holdRbMs = kDefaultHoldMs;
    std::string unknown;  // words not understood, for the log
    std::string refused;  // screens named that are not the HUD's (left alone)

    int Count() const {
        int n = 0;
        for (bool b : hide) n += b ? 1 : 0;
        return n;
    }
    bool operator==(const Settings& o) const {
        for (int i = 0; i < gamemenu::kScreenCount; ++i) {
            if (hide[i] != o.hide[i]) return false;
        }
        return holdRtMs == o.holdRtMs && holdRbMs == o.holdRbMs && unknown == o.unknown &&
               refused == o.refused;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

inline std::string Lower(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

// A screen's number from its name (case not minded) or its number; -1 if neither.
inline int ScreenOf(const std::string& word) {
    if (word.empty()) return -1;
    bool digits = true;
    for (char c : word) digits = digits && c >= '0' && c <= '9';
    if (digits) {
        if (word.size() > 3) return -1;
        const int n = std::atoi(word.c_str());
        return n >= 0 && n < gamemenu::kScreenCount ? n : -1;
    }
    const std::string low = Lower(word);
    for (int i = 0; i < gamemenu::kScreenCount; ++i) {
        if (Lower(gamemenu::kScreenNames[i]) == low) return i;
    }
    return -1;
}

inline Settings Parse(const std::string& text) {
    Settings s;
    bool listed = false;    // a screen, or `none`, was named: the defaults are left out
    bool defaults = false;  // `defaults`
    std::string words;      // the text without comments
    {
        bool comment = false;
        for (char c : text) {
            if (c == '\n' || c == '\r') comment = false;
            if (c == '#') comment = true;
            words += comment ? ' ' : (c == ',' || c == ';' || c == '\t' ? ' ' : c);
        }
    }
    size_t at = 0;
    const auto next = [&](std::string* out) {
        while (at < words.size() && (words[at] == ' ' || words[at] == '\n' || words[at] == '\r')) ++at;
        const size_t from = at;
        while (at < words.size() && words[at] != ' ' && words[at] != '\n' && words[at] != '\r') ++at;
        *out = words.substr(from, at - from);
        return !out->empty();
    };
    const auto note = [](std::string* list, const std::string& w) {
        if (!list->empty()) *list += ' ';
        *list += w;
    };
    std::string word;
    while (next(&word)) {
        const std::string low = Lower(word);
        if (low == "hold_rt" || low == "hold_rb") {
            std::string value;
            char* end = nullptr;
            const bool have = next(&value);
            const double n = have ? std::strtod(value.c_str(), &end) : -1.0;
            if (!have || !end || *end || !(n >= 0.0) || n > kMostHoldMs) {
                note(&s.unknown, word + (have ? " " + value : std::string()));
                continue;
            }
            (low == "hold_rt" ? s.holdRtMs : s.holdRbMs) = static_cast<uint32_t>(n + 0.5);
        } else if (low == "none") {
            listed = true;
        } else if (low == "off") {
            listed = true;
            s.holdRtMs = s.holdRbMs = 0;
        } else if (low == "defaults" || low == "default") {
            defaults = true;
        } else {
            const int id = ScreenOf(word);
            if (id < 0) {
                note(&s.unknown, word);
            } else if (!Hideable(id)) {
                listed = true;
                note(&s.refused, word);
            } else {
                listed = true;
                s.hide[id] = true;
            }
        }
    }
    if (!listed || defaults) {
        for (int id : kDefaultScreens) s.hide[id] = true;
    }
    return s;
}

// "StanceSelect (24), ToolSelect (25)": the screens hidden, for the log.
inline std::string ScreensText(const Settings& s) {
    std::string out;
    for (int i = 0; i < gamemenu::kScreenCount; ++i) {
        if (!s.hide[i]) continue;
        if (!out.empty()) out += ", ";
        out += gamemenu::kScreenNames[i];
        out += " (" + std::to_string(i) + ")";
    }
    return out.empty() ? std::string("none") : out;
}

inline std::string HoldText(uint32_t ms) {
    return ms ? "at most " + std::to_string(ms) + " ms" : std::string("as long as the mod holds it");
}

// --- The root: the mod's RT and RB never held long enough to open a wheel --------------------

class HoldGuard {
public:
    struct Out {
        bool rt = false, rb = false;          // what the game is given
        bool rtCutNow = false, rbCutNow = false;  // this step let it up (for the log)
        uint64_t rtHeldMs = 0, rbHeldMs = 0;  // how long the mod has held it (0: up)
    };

    // One step of the mod's pad: whether its RT and RB are down, `aiming` (LT down: the bow's draw
    // holds RT), `menu` (a game menu is up: neither is cut), now in ms, the limits (0: none).
    Out Step(bool rt, bool rb, bool aiming, bool menu, uint64_t now, uint32_t rtMs, uint32_t rbMs) {
        Out o;
        o.rt = One(&rt_, rt, aiming || menu, now, rtMs, &o.rtCutNow, &o.rtHeldMs);
        o.rb = One(&rb_, rb, menu, now, rbMs, &o.rbCutNow, &o.rbHeldMs);
        return o;
    }
    bool RtCut() const { return rt_.cut; }
    bool RbCut() const { return rb_.cut; }
    uint64_t RtSince() const { return rt_.down ? rt_.since : 0; }
    uint64_t RbSince() const { return rb_.down ? rb_.since : 0; }

private:
    struct Button {
        bool down = false;
        bool cut = false;
        uint64_t since = 0;  // its press, or the end of the exemption
    };
    static bool One(Button* b, bool down, bool exempt, uint64_t now, uint32_t most, bool* cutNow,
                    uint64_t* held) {
        if (!down) {
            *b = Button{};
            return false;
        }
        if (!b->down) {
            b->down = true;
            b->cut = false;
            b->since = now;
        }
        // While exempt (the bow's aim, a menu) the hold is not counted: the limit runs from its end.
        if (exempt && !b->cut) b->since = now;
        *held = now >= b->since ? now - b->since : 0;
        if (!b->cut && most > 0 && !exempt && *held >= most) {
            b->cut = true;
            *cutNow = true;
        }
        return !b->cut;
    }
    Button rt_, rb_;
};

// --- The screens' openings ---------------------------------------------------------------------

// One hidden screen. Fed every image: whether the game has it shown, and whether the mod hid it.
class ScreenWatch {
public:
    // True when this is a new opening (shown after kOpeningGapMs or more not shown): log it.
    bool Update(bool shown, bool hid, uint64_t now) {
        bool opened = false;
        if (shown) {
            opened = !ever_ || now - lastShown_ >= kOpeningGapMs;
            ever_ = true;
            lastShown_ = now;
            if (opened) {
                ++openings_;
                ++allOpenings_;
            }
        }
        if (hid) {
            ++hides_;
            ++allHides_;
        }
        return opened;
    }
    // The counts since the last Take.
    void Take(int* openings, int* hides) {
        *openings = openings_;
        *hides = hides_;
        openings_ = hides_ = 0;
    }
    int AllOpenings() const { return allOpenings_; }
    int AllHides() const { return allHides_; }

private:
    bool ever_ = false;
    uint64_t lastShown_ = 0;
    int openings_ = 0, hides_ = 0;
    int allOpenings_ = 0, allHides_ = 0;
};

// "RT down 320 ms (let up at 150), RB up, LT up": what the mod's pad held, for an opening's line.
inline std::string PadText(uint64_t rtHeldMs, bool rtCut, uint64_t rbHeldMs, bool rbCut, bool lt,
                           uint32_t rtMs, uint32_t rbMs) {
    char text[160];
    const auto one = [](char* out, size_t size, const char* name, uint64_t held, bool cut,
                        uint32_t most) {
        if (!held && !cut) return std::snprintf(out, size, "%s up", name);
        return std::snprintf(out, size, "%s down %llu ms%s", name,
                             static_cast<unsigned long long>(held),
                             cut ? (std::string(" (let up for the game at ") + std::to_string(most) +
                                    " ms)").c_str()
                                 : "");
    };
    char rt[64], rb[64];
    one(rt, sizeof(rt), "RT", rtHeldMs, rtCut, rtMs);
    one(rb, sizeof(rb), "RB", rbHeldMs, rbCut, rbMs);
    std::snprintf(text, sizeof(text), "%s, %s, LT %s", rt, rb, lt ? "down" : "up");
    return text;
}

}  // namespace tsv::hudhide
