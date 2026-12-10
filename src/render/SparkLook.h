#pragma once

// How the sparks look (sparks.txt, read live): the words the owner can tune, with no game or
// Windows code, so it is tested on its own (sparks_selftest).
//
// The owner, 2026-12-10: "Can we make the sparks a little bit fancier? Perhaps give them some
// bloom? or a bit brighter glow." No full-screen bloom (too dear in VR): each spark carries its
// own wide, faint halo (as the flame's tongues do), a brighter white-hot core, a short bright pop
// where the blades met, and embers that cool from orange to red as they fall.
//
//   glow <x>        the halo round each spark and the flash (0 none, default 1, at most 4)
//   bright <x>      the white-hot core (default 1.3, from 0.2 to 4; 1 was the old look)
//   flash on|off    the flash and the pop where blades meet (default on)
//   embers on|off   a third of the sparks fall as embers, orange to red (default on)
//   size <x>        how thick the sparks and how wide the flash (default 1, 0.25 to 4)
//
// An empty file (or no file) is the defaults. Unknown words, and `#` to the end of a line, are
// left out; a number that cannot be read keeps the default.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace tsv::sparks {

inline constexpr float kGlowDefault = 1.0f, kGlowMost = 4.0f;
inline constexpr float kBrightDefault = 1.3f, kBrightLeast = 0.2f, kBrightMost = 4.0f;
inline constexpr float kLookSizeDefault = 1.0f, kLookSizeLeast = 0.25f, kLookSizeMost = 4.0f;

struct Look {
    float glow = kGlowDefault;
    float bright = kBrightDefault;
    float size = kLookSizeDefault;
    bool flash = true;
    bool embers = true;

    bool operator==(const Look& o) const {
        return glow == o.glow && bright == o.bright && size == o.size && flash == o.flash &&
               embers == o.embers;
    }
    bool operator!=(const Look& o) const { return !(*this == o); }
};

namespace lookdetail {

inline float Clamp(float v, float least, float most) {
    return v < least ? least : v > most ? most : v;
}

// A number, or false (and `out` unchanged) if it is not one.
inline bool Number(const std::string& word, float* out) {
    if (word.empty()) {
        return false;
    }
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end != word.c_str() + word.size() || !std::isfinite(v)) {
        return false;
    }
    *out = v;
    return true;
}

// 1 on, 0 off, -1 neither.
inline int OnOff(const std::string& word) {
    if (word == "on" || word == "1" || word == "yes" || word == "true") {
        return 1;
    }
    if (word == "off" || word == "0" || word == "no" || word == "false") {
        return 0;
    }
    return -1;
}

}  // namespace lookdetail

// The words of sparks.txt (any case).
inline Look ParseLook(const std::string& text) {
    Look look;
    std::string words[256];
    int count = 0;
    std::string word;
    bool comment = false;
    const auto end = [&] {
        if (!word.empty() && count < 256) {
            words[count++] = word;
        }
        word.clear();
    };
    for (char c : text) {
        if (c == '\n' || c == '\r') {
            end();
            comment = false;
            continue;
        }
        if (comment) {
            continue;
        }
        if (c == '#') {
            end();
            comment = true;
        } else if (c == ' ' || c == '\t' || c == ',' || c == ';' || c == '=') {
            end();
        } else {
            word += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }
    }
    end();
    for (int i = 0; i + 1 < count; ++i) {
        const std::string& key = words[i];
        const std::string& value = words[i + 1];
        float v = 0.0f;
        int on = -1;
        if (key == "glow" && lookdetail::Number(value, &v)) {
            look.glow = lookdetail::Clamp(v, 0.0f, kGlowMost);
            ++i;
        } else if (key == "bright" && lookdetail::Number(value, &v)) {
            look.bright = lookdetail::Clamp(v, kBrightLeast, kBrightMost);
            ++i;
        } else if (key == "size" && lookdetail::Number(value, &v)) {
            look.size = lookdetail::Clamp(v, kLookSizeLeast, kLookSizeMost);
            ++i;
        } else if (key == "flash" && (on = lookdetail::OnOff(value)) >= 0) {
            look.flash = on == 1;
            ++i;
        } else if (key == "embers" && (on = lookdetail::OnOff(value)) >= 0) {
            look.embers = on == 1;
            ++i;
        }
    }
    return look;
}

// The log's words: "glow 1.0, bright 1.3, flash on, embers on, size 1.0".
inline std::string LookText(const Look& look) {
    char text[96];
    std::snprintf(text, sizeof(text), "glow %.1f, bright %.1f, flash %s, embers %s, size %.1f",
                  static_cast<double>(look.glow), static_cast<double>(look.bright),
                  look.flash ? "on" : "off", look.embers ? "on" : "off",
                  static_cast<double>(look.size));
    return text;
}

}  // namespace tsv::sparks
