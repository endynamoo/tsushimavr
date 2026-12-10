#pragma once

// What the drawn katana's rays stop at, by the flags of an object's collision entry
// (`[entry]+0x68`, RE-NOTES.md "Object flags") and the surface type of what is met
// (docs/BLADE-TREES.md). No game code here, so it can be tested on its own
// (blade_layers_selftest).
//
// The blade casts two rays (CameraProbe.cpp TouchSwordWorld):
// 1. groundray::CastSolid: entries with any of `solid`'s flags (0x2, physical_sword.txt).
//    Walls 0x3B, rocks 0x83B and most tree trunks 0x103B have it.
// 2. groundray::CastHard: entries with none of `solid`'s flags, nor of `skip`'s, nor grass's
//    or water's. Until 2026-12-04 it stopped only at a hard surface type (Wood, Stone...),
//    and went through Unspecified. Some trees have no 0x2: bout 33 met Wood with 0x1 only,
//    and bouts 81 and 84 went through Unspecified with 0x1 only. Tree trunks have parts that
//    are Unspecified (bout 21). So it now also stops at what has any of `extra`'s flags,
//    whatever its surface type, unless that type is soft (leaves, water, bodies, cloth).
//
// blade_layers.txt (a development switch, all optional, one per line, `#` comments):
//   solid 0x2              the first ray's flags (wins over physical_sword.txt's)
//   extra 0x1801           the second ray stops at these whatever the surface (0: as before)
//   skip 0x604             never met by the second ray: 0x400 foliage, 0x200 grass, 0x4 water
//   soft 1 6 8 10 13 21    surface types that `extra` does not stop at
//   probe on               the bladeprobe: log lines (off: none)
// and what a held blade stops at on Jin himself (SwordBody.h Armour, docs/SWORD-BODY.md):
//   body armour on         his armour's extent round his bare body (off: the bare capsules)
//   body_pad chest 3       cm his armour stands out, by region: torso chest shoulder arm
//                          forearm skirt thigh shin, or `all` (0 to 30)

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/SwordBody.h"

namespace tsv::bladelayers {

inline constexpr uint32_t kGrassFlag = 0x200;   // grass and bushes (RE-NOTES.md)
inline constexpr uint32_t kWaterFlag = 0x4;
inline constexpr uint32_t kFoliageFlag = 0x400;  // leaves: 0x420, 0x428, 0x520 (bouts 41, 62, 108, 124)

// The ground's flag (the game's own ground filters), rocks' 0x800 and trees' 0x1000.
inline constexpr uint32_t kExtra = 0x1 | 0x800 | 0x1000;
inline constexpr uint32_t kSkip = kFoliageFlag | kGrassFlag | kWaterFlag;
inline constexpr uint32_t kSolid = 0x2;

// Surface numbers (NativeDrop.h): 1 Leaves, 6 Water, 8 Body, 10 Grass, 13 Fabric, 21 Puddle,
// 24 RedGoo, 25 Ink.
inline constexpr uint32_t Bit(int surface) {
    return surface >= 0 && surface < 32 ? 1u << surface : 0u;
}
inline constexpr uint32_t kSoft = Bit(1) | Bit(6) | Bit(8) | Bit(10) | Bit(13) | Bit(21) |
                                  Bit(24) | Bit(25);

struct Layers {
    uint32_t solid = 0;  // 0: physical_sword.txt's
    uint32_t extra = kExtra;
    uint32_t skip = kSkip;
    uint32_t soft = kSoft;
    bool probe = true;
    swordbody::Armour armour;  // the held blades' stop at Jin himself
};

// The rule of the second ray. All zero: as before 2026-12-04 (the hands use that).
struct Rule {
    uint32_t extra = 0;
    uint32_t skip = 0;
    uint32_t soft = 0;
    bool passProps = false;  // breakable props are gone through (a cut, PropKind.h)
};

inline Rule RuleOf(const Layers& layers) { return {layers.extra, layers.skip, layers.soft}; }

// The same materials as contactsparks::Hard: what stops the second ray whatever its flags.
inline bool HardSurface(int surface) {
    switch (surface) {
        case 2:   // Stone
        case 3:   // SolidMetal
        case 4:   // Ice
        case 5:   // Bamboo
        case 7:   // Wood
        case 12:  // Tile
        case 23:  // RiverRock
            return true;
        default:
            return false;
    }
}

// Whether the second ray's filter keeps an entry with these flags at all (before who owns
// it is asked): none of the first ray's, nor skipped, nor grass or water.
inline bool SecondKeeps(uint32_t flags, uint32_t solid, const Rule& rule) {
    return !(flags & (solid | rule.skip | kGrassFlag | kWaterFlag));
}

enum class Stop : uint8_t { Through, Hard, Flag };

inline const char* StopName(Stop stop) {
    switch (stop) {
        case Stop::Hard: return "hard surface";
        case Stop::Flag: return "flag";
        default: return "through";
    }
}

// Whether the second ray stops at what it met. flags: -1 if not known.
inline Stop SecondStops(int surface, int64_t flags, const Rule& rule) {
    if (HardSurface(surface)) {
        return Stop::Hard;
    }
    if (flags >= 0 && (static_cast<uint32_t>(flags) & rule.extra) &&
        !(rule.soft & Bit(surface)) && surface >= 0) {
        return Stop::Flag;
    }
    return Stop::Through;
}

// A number such as 0x1801 or 6144. False if it is not one.
inline bool ParseNumber(const char* text, uint32_t* out) {
    if (!text || !*text) {
        return false;
    }
    char* end = nullptr;
    const unsigned long value = std::strtoul(text, &end, 0);
    if (end == text || (*end && *end != '#')) {
        return false;
    }
    *out = static_cast<uint32_t>(value);
    return true;
}

// Reads blade_layers.txt's text. Lines not understood are counted in `bad` and leave what
// they would set as it was.
inline Layers Parse(const std::string& text, int* bad) {
    Layers layers;
    int wrong = 0;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) {
            line.resize(hash);
        }
        char* words[8] = {};
        int count = 0;
        // Split on blanks.
        for (char* p = line.data(); p && count < 8;) {
            while (*p == ' ' || *p == '\t' || *p == '\r') {
                ++p;
            }
            if (!*p) {
                break;
            }
            words[count++] = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r') {
                ++p;
            }
            if (*p) {
                *p++ = '\0';
            }
        }
        if (count == 0) {
            continue;
        }
        const char* name = words[0];
        uint32_t value = 0;
        if (std::strcmp(name, "solid") == 0 || std::strcmp(name, "extra") == 0 ||
            std::strcmp(name, "skip") == 0) {
            if (count != 2 || !ParseNumber(words[1], &value)) {
                ++wrong;
                continue;
            }
            (name[1] == 'o' ? layers.solid : name[1] == 'x' ? layers.extra : layers.skip) = value;
        } else if (std::strcmp(name, "soft") == 0) {
            uint32_t bits = 0;
            bool ok = true;
            for (int i = 1; i < count && ok; ++i) {
                ok = ParseNumber(words[i], &value) && value < 32;
                bits |= ok ? Bit(static_cast<int>(value)) : 0u;
            }
            if (!ok) {
                ++wrong;
                continue;
            }
            layers.soft = bits;
        } else if (std::strcmp(name, "probe") == 0) {
            if (count != 2 || (std::strcmp(words[1], "on") != 0 && std::strcmp(words[1], "off") != 0)) {
                ++wrong;
                continue;
            }
            layers.probe = std::strcmp(words[1], "on") == 0;
        } else if (std::strcmp(name, "body") == 0) {
            if (count != 3 ||
                (std::strcmp(words[1], "armour") != 0 && std::strcmp(words[1], "armor") != 0) ||
                (std::strcmp(words[2], "on") != 0 && std::strcmp(words[2], "off") != 0)) {
                ++wrong;
                continue;
            }
            layers.armour.on = std::strcmp(words[2], "on") == 0;
        } else if (std::strcmp(name, "body_pad") == 0) {
            const bool all = count == 3 && std::strcmp(words[1], "all") == 0;
            const int region = count == 3 ? swordbody::RegionOf(words[1]) : -1;
            char* end = nullptr;
            const float cm = count == 3 ? std::strtof(words[2], &end) : -1.0f;
            if ((!all && region < 0) || !end || end == words[2] || *end || !(cm >= 0.0f) ||
                !(cm <= swordbody::kMostPad)) {
                ++wrong;
                continue;
            }
            for (int r = 0; r < swordbody::kRegions; ++r) {
                if (all || r == region) {
                    layers.armour.pad[r] = cm;
                }
            }
        } else {
            ++wrong;
        }
    }
    if (bad) {
        *bad = wrong;
    }
    return layers;
}

// "torso 3, chest 3, ..." for the log: the armour's pads, or "off (his bare body)".
inline void ArmourText(const swordbody::Armour& armour, char* out, size_t size) {
    if (!armour.on) {
        std::snprintf(out, size, "off (his bare body)");
        return;
    }
    size_t used = 0;
    for (int r = 0; r < swordbody::kRegions && used < size; ++r) {
        const int n = std::snprintf(out + used, size - used, "%s%s %.1f", r ? ", " : "",
                                    swordbody::RegionName(r), static_cast<double>(armour.Pad(r)));
        if (n < 0) {
            break;
        }
        used += static_cast<size_t>(n);
    }
}

// Which objects have already been told in the log: one line per object (its entry).
class Seen {
public:
    static constexpr int kSize = 64;
    // True the first time an entry is given (since it was pushed out by kSize others).
    bool First(uintptr_t entry) {
        if (!entry) {
            return false;
        }
        for (int i = 0; i < kSize; ++i) {
            if (entries_[i] == entry) {
                return false;
            }
        }
        entries_[next_] = entry;
        next_ = (next_ + 1) % kSize;
        return true;
    }
    void Clear() { *this = Seen(); }

private:
    uintptr_t entries_[kSize] = {};
    int next_ = 0;
};

// At most `count` lines in each `period` ms.
class Limit {
public:
    Limit(unsigned count, uint64_t period) : count_(count), period_(period) {}
    bool Allow(uint64_t now) {
        if (now - start_ >= period_ || start_ == 0) {
            start_ = now == 0 ? 1 : now;
            used_ = 0;
        }
        if (used_ >= count_) {
            ++dropped_;
            return false;
        }
        ++used_;
        return true;
    }
    unsigned TakeDropped() {
        const unsigned d = dropped_;
        dropped_ = 0;
        return d;
    }

private:
    unsigned count_;
    uint64_t period_;
    uint64_t start_ = 0;
    unsigned used_ = 0;
    unsigned dropped_ = 0;
};

// When to look at what is near a fast tip that met nothing (the census): the tip moved at
// least kFastTip cm/s, nothing stopped the blade in this image, and the last look was at
// least kCensusGap ms ago.
inline constexpr float kFastTip = 150.0f;
inline constexpr uint64_t kCensusGap = 500;
inline bool WantCensus(float tipSpeed, bool hitThisImage, uint64_t now, uint64_t lastCensus) {
    return tipSpeed >= kFastTip && !hitThisImage && (lastCensus == 0 || now - lastCensus >= kCensusGap);
}

// "0x103B" etc. for the log, or "?" if not known.
inline void FlagText(int64_t flags, char* out, size_t size) {
    if (flags >= 0) {
        std::snprintf(out, size, "0x%llX", static_cast<unsigned long long>(flags));
    } else {
        std::snprintf(out, size, "?");
    }
}

}  // namespace tsv::bladelayers
