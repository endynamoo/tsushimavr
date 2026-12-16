#pragma once

// hud_style.txt: the game's own HUD options as its scripts see them, without touching the save
// (docs/HUD-PERIPHERAL-CUES.md 2.3 and build step 6).
//
// [static, build v1053.9.1110.1020] The gameplay and accessibility options are fields of the
// profile block at +0x1CF52B0, saved with the game's save:
//   - "hudstylek", the HUD Style (int +0x1CF52F8): 0 Standard, 1 Minimal (the names at +0x8325B0;
//     public guides call it "Expert": no text on button prompts, no stagger bar, no low-health
//     icon, no detection indicator). Its getter +0x98C620 (`mov eax, [+0x1CF52F8]; ret`) is called
//     only by the script native +0xD0C220;
//   - "show_arrow_indicator", the Projectile Indicator (byte +0x1CF534E): a mark over archers about
//     to shoot, and at the side of the view for archers off screen. Its getter +0x98B0A0 (`movzx
//     eax, byte [+0x1CF534E]; ret`) is called by the script native +0xD0E980; two native reads
//     (+0x693698, +0x6A509F) look at the byte itself and are not changed.
// The mod hooks the getters (an inline hook each, installed the first time a word asks for it):
// the scripts get the mod's value, and the player's own choice in the save is never written. The
// scripts may keep the style until the HUD refreshes ("HudstylekRefreshed"), so a change made in
// play may wait for the next load.
//
// Words (`#` starts a comment; no file or an empty file: the game's own options, no hook):
//   minimal              the scripts see HUD Style Minimal (an A/B only: it also takes the text
//                        off the button prompts, which a VR player without a pad needs)
//   standard             they see Standard
//   arrow_indicator 0|1  they see the Projectile Indicator off (0) or on (1). `arrow_indicator 0`
//                        is for when the mod's own edge cue for arrows ships (feat/peripheral-cues)
//   own                  the game's own for both (the same as no word)
//
// Pure (no Windows, no game): hud_hide_selftest.

#include <cstdint>
#include <string>

namespace tsv::hudstyle {

inline constexpr const char* kName = "hud style";
inline constexpr const wchar_t* kFile = L"hud_style.txt";

// [static] the getters, their bytes (the rip-relative displacement included) and their fields.
inline constexpr uint32_t kStyleGetter = 0x98C620;
inline constexpr uint8_t kStyleGetterBytes[] = {0x8B, 0x05, 0xD2, 0x8C, 0x36, 0x01, 0xC3};
inline constexpr uint32_t kStyleField = 0x1CF52F8;
inline constexpr uint32_t kArrowGetter = 0x98B0A0;
inline constexpr uint8_t kArrowGetterBytes[] = {0x0F, 0xB6, 0x05, 0xA7, 0xA2, 0x36, 0x01, 0xC3};
inline constexpr uint32_t kArrowField = 0x1CF534E;

// The field a getter's rip-relative load reads: its displacement after the instruction's end.
inline constexpr uint32_t FieldOf(uint32_t getter, uint32_t instructionLength, int32_t displacement) {
    return static_cast<uint32_t>(static_cast<int64_t>(getter) + instructionLength + displacement);
}
static_assert(FieldOf(kStyleGetter, 6, 0x01368CD2) == kStyleField, "the HUD style's field");
static_assert(FieldOf(kArrowGetter, 7, 0x0136A2A7) == kArrowField, "the arrow indicator's field");

inline constexpr int kOwn = -1;  // the game's own value
inline constexpr int kStandard = 0, kMinimal = 1;

struct Settings {
    int style = kOwn;  // kOwn, kStandard or kMinimal
    int arrow = kOwn;  // kOwn, 0 or 1
    std::string unknown;

    bool Any() const { return style != kOwn || arrow != kOwn; }
    bool operator==(const Settings& o) const {
        return style == o.style && arrow == o.arrow && unknown == o.unknown;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

inline Settings Parse(const std::string& text) {
    Settings s;
    std::string clean;
    bool comment = false;
    for (char c : text) {
        if (c == '\n' || c == '\r') comment = false;
        if (c == '#') comment = true;
        char d = comment ? ' ' : c;
        if (d >= 'A' && d <= 'Z') d = static_cast<char>(d - 'A' + 'a');
        clean += d == '\t' || d == ',' || d == ';' || d == '\n' || d == '\r' ? ' ' : d;
    }
    size_t at = 0;
    const auto next = [&](std::string* out) {
        while (at < clean.size() && clean[at] == ' ') ++at;
        const size_t from = at;
        while (at < clean.size() && clean[at] != ' ') ++at;
        *out = clean.substr(from, at - from);
        return !out->empty();
    };
    const auto note = [&](const std::string& w) {
        if (!s.unknown.empty()) s.unknown += ' ';
        s.unknown += w;
    };
    std::string word;
    while (next(&word)) {
        if (word == "minimal" || word == "expert") {
            s.style = kMinimal;
        } else if (word == "standard") {
            s.style = kStandard;
        } else if (word == "own") {
            s.style = s.arrow = kOwn;
        } else if (word == "arrow_indicator") {
            std::string v;
            if (next(&v) && (v == "0" || v == "1")) {
                s.arrow = v == "1" ? 1 : 0;
            } else {
                note(word + (v.empty() ? "" : " " + v));
            }
        } else {
            note(word);
        }
    }
    return s;
}

inline const char* StyleName(int v) {
    return v == kMinimal ? "Minimal" : v == kStandard ? "Standard" : v == kOwn ? "the game's own" : "?";
}
inline const char* ArrowName(int v) {
    return v == 1 ? "on" : v == 0 ? "off" : v == kOwn ? "the game's own" : "?";
}

// What a getter returns: the mod's value when it has one, else the game's own.
inline uint32_t Answer(int forced, uint32_t own) {
    return forced == kOwn ? own : static_cast<uint32_t>(forced);
}

}  // namespace tsv::hudstyle
