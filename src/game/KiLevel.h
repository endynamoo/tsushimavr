#pragma once

// Ki levels (ki_levels.txt, docs/KI-LEVELS.md; 2026-12-18, the beta day): a power level for the
// onryō and for every enemy, Legends' gear Ki and Destiny 2's Power as the public models. The
// owner: "It needs to be something we control like how destiny 2 did its power levels or how
// legends starts you off weak and enemies with higher ki than you you have a hard time damaging
// and beating, although you still can if you play perfect ... ki sense as a jutsu or focused
// hearing where it shows an up, down, or - ... Then we can use this to create a story path and
// the closer you get to Khan to higher the ki of enemies and bosses."
//
// Not the Ki keys (Ki.h: the pool the abilities spend). This is a LEVEL, 1 to 150:
//   - the onryō's: the weighted average of the worn pieces' Ki (Gear.h Item::level, 1 to 120;
//     an empty slot counts `bare`), plus `hara` per rank of the skill tree's Hara, at most `cap`;
//   - an enemy's: his place's band (the island's three regions, rising toward the north and the
//     Khan), his class (HitsToKill.h Kind), the fortify level of the Mongol-held place he stands
//     in (Territory.h), the Khan's ring, and a small steady jitter by who he is;
//   - the delta (his minus yours) scales a plain strike's damage (down when he is above you) and
//     the damage he does to you (up), each bounded; perfect play ignores it (Strike below);
//   - Ki sense: an up mark over him when he is more than `even` (10) above you, a down mark when
//     more than 10 below, a dash within 10.
//
// ki_levels.txt (nothing without it: SHIPPED OFF until the owner tunes it), words on any line,
// `#` a comment, `=` or spaces between a word and its numbers:
//   on                          the levels, their log and Ki sense (and the scaling, below)
//   scale off                   no damage scaled (levels, log and sense only)
//   sense focus|always|off      Ki sense with the focused hearing (the grip at the right ear;
//                               the default), always, or never
//   sense_radius <m>            the marks within this of the onryō (30)
//   bare <ki>                   an empty slot (10)        cap <ki>      the onryō's most (120)
//   hara <ki>                   per rank of Hara (2)
//   band <region> <low> <high>  izuhara 10 40, toyotama 40 70, kamiagata 70 100
//   borders <m> <m>             the regions' borders north along the island (-2470 2150) [guess]
//   class <kind> <ki>           normal 0, brute 5, oni 8, oni_brute 12, elite 10, boss 20
//   fort <ki>                   per fortify level of the place he stands in (5)
//   fortress <ki>               more in a fortress (5)    fort_radius <m>   (150)
//   khan <x m> <y m> <r m> <ki> up to <ki> more nearer the Khan's place, within r (none)
//   jitter <ki>                 each enemy's own steady +- (3)
//   even <ki>                   Ki sense's dash band (10)
//   dealt <x per 10> <least>    your plain strikes per 10 he is above you (0.85, at least 0.35)
//   dealt_down <x> <most>       per 10 he is below you (1.08, at most 1.25)
//   taken <x per 10> <most>     his hits on you per 10 he is above you (1.15, at most 2.5)
//   taken_down <x> <least>      per 10 he is below you (0.92, at least 0.6)
//   opening <s>                 after a perfect parry or dodge on him, your strikes on him ignore
//                               the delta this long (2.5)
// Stage 2 (docs/KI-LEVELS.md 6, 7 and 5):
//   drops off                   the drops keep Gear.h's levels (default: at the enemy's Ki, DropLevel)
//   ki_slot <epic> <legendary>  the chance an Epic / a Legendary charm or chest piece dropped
//                               carries the Ki-slot perk (0.25 0.5); +2 slots at most from gear
//   sense_jutsu <s> <m>         Ki sense cast as a jutsu (Reigan's signs, a stand-in): this long
//                               and this far with one hand, x the row's power with two (15 40)
//   sense_close <m>             a marked enemy this near: its Ki written over its mark (8; 0 none)
//
// Pure: no game or Windows code (tests/ki_level_selftest.cpp). The game side is KiLevelGame.cpp.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/Gear.h"
#include "game/HitsToKill.h"

namespace tsv::kilevel {

inline constexpr const char* kName = "ki levels";
inline constexpr int kLeast = 1, kMost = 150;
inline constexpr int kMostGearSlots = 2;  // the Ki slots gear may add (docs/KI-LEVELS.md 6)

// --- The island's regions (docs/WAR-TABLE.md "Which way is north": +y is north, cm) ---------

enum class Region : uint8_t { Izuhara, Toyotama, Kamiagata, Count };
inline constexpr int kRegions = static_cast<int>(Region::Count);

inline const char* RegionName(Region r) {
    switch (r) {
        case Region::Izuhara: return "Izuhara";
        case Region::Toyotama: return "Toyotama";
        case Region::Kamiagata: return "Kamiagata";
        default: return "?";
    }
}

// The occupation dump's 683 map locations span y -7087 m to +6775 m (docs/WAR-TABLE.md).
inline constexpr float kSouthM = -7087.0f, kNorthM = 6775.0f;

enum class SenseMode : uint8_t { Focus, Always, Off };

struct Config {
    bool on = false;
    bool scale = true;
    SenseMode sense = SenseMode::Focus;
    float senseRadiusM = 30.0f;
    float bare = 10.0f;
    float cap = 120.0f;
    float hara = 2.0f;
    float band[kRegions][2] = {{10.0f, 40.0f}, {40.0f, 70.0f}, {70.0f, 100.0f}};
    // [guess] the thirds of the dump's span; Omi village (y +1830 m) falls in Toyotama, as in the game.
    float borderM[2] = {-2470.0f, 2150.0f};
    float cls[hitskill::kKinds] = {0.0f, 5.0f, 8.0f, 12.0f, 10.0f, 20.0f};
    float fort = 5.0f;
    float fortress = 5.0f;
    float fortRadiusM = 150.0f;
    bool khan = false;
    float khanM[2] = {0.0f, 0.0f};
    float khanRadiusM = 0.0f;
    float khanKi = 0.0f;
    float jitter = 3.0f;
    float even = 10.0f;
    float dealt = 0.85f, dealtLeast = 0.35f;
    float dealtDown = 1.08f, dealtMost = 1.25f;
    float taken = 1.15f, takenMost = 2.5f;
    float takenDown = 0.92f, takenLeast = 0.6f;
    float openingS = 2.5f;
    // Stage 2.
    bool drops = true;
    float slotEpic = 0.25f, slotLegendary = 0.5f;
    float senseJutsuS = 15.0f, senseJutsuM = 40.0f;
    float senseCloseM = 8.0f;
};

namespace detail {
inline bool Num(const std::string& w, float low, float high, float* out) {
    if (w.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(w.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v) || v < low || v > high) return false;
    *out = v;
    return true;
}
}  // namespace detail

// The words of ki_levels.txt; `present` false: the defaults, off.
inline Config Parse(const std::string& text, bool present) {
    Config c;
    if (!present) return c;
    constexpr int kMostWords = 160;
    std::string w[kMostWords];
    int n = 0;
    std::string word;
    bool comment = false;
    for (size_t i = 0; i <= text.size() && n < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : '\n';
        if (ch == '#') comment = true;
        if (ch == '\n') comment = false;
        const bool gap = comment || std::isspace(static_cast<unsigned char>(ch)) || ch == ',' || ch == '=' || ch == '#';
        if (gap) {
            if (!word.empty()) {
                w[n++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto at = [&](int i) -> std::string { return i < n ? w[i] : std::string(); };
    for (int i = 0; i < n; ++i) {
        const std::string& k = w[i];
        float a = 0.0f, b = 0.0f, d = 0.0f, e = 0.0f;
        if (k == "on") {
            c.on = true;
        } else if (k == "off") {
            c.on = false;
        } else if (k == "scale") {
            if (at(i + 1) == "off") c.scale = false, ++i;  // its word is not the file's own on/off
            else if (at(i + 1) == "on") c.scale = true, ++i;
        } else if (k == "sense") {
            const std::string m = at(i + 1);
            if (m == "focus") c.sense = SenseMode::Focus, ++i;
            else if (m == "always") c.sense = SenseMode::Always, ++i;
            else if (m == "off") c.sense = SenseMode::Off, ++i;
        } else if (k == "sense_radius") {
            detail::Num(at(i + 1), 2.0f, 100.0f, &c.senseRadiusM);
        } else if (k == "bare") {
            detail::Num(at(i + 1), 1.0f, 120.0f, &c.bare);
        } else if (k == "cap") {
            detail::Num(at(i + 1), 1.0f, 150.0f, &c.cap);
        } else if (k == "hara") {
            detail::Num(at(i + 1), 0.0f, 20.0f, &c.hara);
        } else if (k == "band") {
            const std::string r = at(i + 1);
            int region = -1;
            for (int j = 0; j < kRegions; ++j) {
                std::string name = RegionName(static_cast<Region>(j));
                for (char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (r == name) region = j;
            }
            if (region >= 0 && detail::Num(at(i + 2), 1.0f, 150.0f, &a) && detail::Num(at(i + 3), 1.0f, 150.0f, &b) &&
                b >= a) {
                c.band[region][0] = a;
                c.band[region][1] = b;
            }
        } else if (k == "borders") {
            if (detail::Num(at(i + 1), kSouthM, kNorthM, &a) && detail::Num(at(i + 2), kSouthM, kNorthM, &b) && b > a) {
                c.borderM[0] = a;
                c.borderM[1] = b;
            }
        } else if (k == "class") {
            const std::string kind = at(i + 1);
            for (int j = 0; j < hitskill::kKinds; ++j) {
                if (kind == hitskill::Name(static_cast<hitskill::Kind>(j)) && detail::Num(at(i + 2), -50.0f, 100.0f, &a)) {
                    c.cls[j] = a;
                }
            }
        } else if (k == "fort") {
            detail::Num(at(i + 1), 0.0f, 50.0f, &c.fort);
        } else if (k == "fortress") {
            detail::Num(at(i + 1), 0.0f, 50.0f, &c.fortress);
        } else if (k == "fort_radius") {
            detail::Num(at(i + 1), 10.0f, 1000.0f, &c.fortRadiusM);
        } else if (k == "khan") {
            if (detail::Num(at(i + 1), -20000.0f, 20000.0f, &a) && detail::Num(at(i + 2), -20000.0f, 20000.0f, &b) &&
                detail::Num(at(i + 3), 1.0f, 20000.0f, &d) && detail::Num(at(i + 4), 0.0f, 100.0f, &e)) {
                c.khan = true;
                c.khanM[0] = a;
                c.khanM[1] = b;
                c.khanRadiusM = d;
                c.khanKi = e;
            }
        } else if (k == "jitter") {
            detail::Num(at(i + 1), 0.0f, 20.0f, &c.jitter);
        } else if (k == "even") {
            detail::Num(at(i + 1), 0.0f, 50.0f, &c.even);
        } else if (k == "dealt") {
            if (detail::Num(at(i + 1), 0.1f, 1.0f, &a) && detail::Num(at(i + 2), 0.05f, 1.0f, &b)) {
                c.dealt = a;
                c.dealtLeast = b;
            }
        } else if (k == "dealt_down") {
            if (detail::Num(at(i + 1), 1.0f, 3.0f, &a) && detail::Num(at(i + 2), 1.0f, 5.0f, &b)) {
                c.dealtDown = a;
                c.dealtMost = b;
            }
        } else if (k == "taken") {
            if (detail::Num(at(i + 1), 1.0f, 3.0f, &a) && detail::Num(at(i + 2), 1.0f, 10.0f, &b)) {
                c.taken = a;
                c.takenMost = b;
            }
        } else if (k == "taken_down") {
            if (detail::Num(at(i + 1), 0.1f, 1.0f, &a) && detail::Num(at(i + 2), 0.05f, 1.0f, &b)) {
                c.takenDown = a;
                c.takenLeast = b;
            }
        } else if (k == "opening") {
            detail::Num(at(i + 1), 0.0f, 10.0f, &c.openingS);
        } else if (k == "drops") {
            if (at(i + 1) == "off") c.drops = false, ++i;  // its word is not the file's own on/off
            else if (at(i + 1) == "on") c.drops = true, ++i;
        } else if (k == "ki_slot") {
            if (detail::Num(at(i + 1), 0.0f, 1.0f, &a) && detail::Num(at(i + 2), 0.0f, 1.0f, &b)) {
                c.slotEpic = a;
                c.slotLegendary = b;
            }
        } else if (k == "sense_jutsu") {
            if (detail::Num(at(i + 1), 1.0f, 120.0f, &a) && detail::Num(at(i + 2), 2.0f, 60.0f, &b)) {
                c.senseJutsuS = a;
                c.senseJutsuM = b;
            }
        } else if (k == "sense_close") {
            detail::Num(at(i + 1), 0.0f, 30.0f, &c.senseCloseM);
        }
    }
    return c;
}

inline int Clamp(float v) {
    if (!std::isfinite(v)) return kLeast;
    const int r = static_cast<int>(std::lround(v));
    return r < kLeast ? kLeast : r > kMost ? kMost : r;
}

// --- The onryō's level -----------------------------------------------------------------------

// The slots that count and their weights (13 in all, over ten places): the katana 3, the chest 2, the rest 1.
// The two masks share one place (the higher of them). Legends: the Ki shown is the average of
// the equipped gear [public: Kotaku 2020, docs/KI-LEVELS.md]; ours weighs the katana and the
// chest more, as the pieces that matter most in a fight [ours].
struct Weighted {
    gear::Slot slot;
    float weight;
};
inline constexpr Weighted kWeights[] = {
    {gear::Slot::Katana, 3.0f}, {gear::Slot::Chest, 2.0f},   {gear::Slot::Head, 1.0f},
    {gear::Slot::MaskHalf, 1.0f}, {gear::Slot::Gadget1, 1.0f}, {gear::Slot::Gadget2, 1.0f},
    {gear::Slot::Back, 1.0f},   {gear::Slot::Charm1, 1.0f},  {gear::Slot::Charm2, 1.0f},
    {gear::Slot::Charm3, 1.0f},
};
inline constexpr int kWeighted = static_cast<int>(sizeof(kWeights) / sizeof(kWeights[0]));

struct Onryo {
    int level = kLeast;
    float gearAverage = 0.0f;  // before Hara and the cap
    int pieces = 0;            // slots with a piece of ours
    float haraKi = 0.0f;
    bool capped = false;
};

inline float SlotLevel(const gear::Inventory& inv, gear::Slot s, float bare) {
    const gear::Item* item = &inv.In(s);
    if (s == gear::Slot::MaskHalf) {  // the two masks: the higher one worn
        const gear::Item& full = inv.In(gear::Slot::MaskFull);
        if (full.Valid() && (!item->Valid() || full.level > item->level)) item = &full;
    }
    if (!item->Valid()) return bare;
    const int l = item->level < gear::kLeastLevel ? gear::kLeastLevel
                  : item->level > gear::kMostLevel ? gear::kMostLevel
                                                   : item->level;
    return static_cast<float>(l);
}

inline Onryo OnryoLevel(const Config& c, const gear::Inventory* inv, int haraRank) {
    Onryo o;
    float sum = 0.0f, weights = 0.0f;
    for (const Weighted& w : kWeights) {
        float l = c.bare;
        if (inv) {
            l = SlotLevel(*inv, w.slot, c.bare);
            const bool worn = inv->In(w.slot).Valid() || (w.slot == gear::Slot::MaskHalf && inv->In(gear::Slot::MaskFull).Valid());
            o.pieces += worn ? 1 : 0;
        }
        sum += l * w.weight;
        weights += w.weight;
    }
    o.gearAverage = weights > 0.0f ? sum / weights : c.bare;
    o.haraKi = haraRank > 0 ? c.hara * static_cast<float>(haraRank) : 0.0f;
    float v = o.gearAverage + o.haraKi;
    if (v > c.cap) {
        v = c.cap;
        o.capped = true;
    }
    o.level = Clamp(v);
    return o;
}

// --- An enemy's level ------------------------------------------------------------------------

inline Region RegionOf(const Config& c, float yCm) {
    const float y = yCm / 100.0f;
    return y < c.borderM[0] ? Region::Izuhara : y < c.borderM[1] ? Region::Toyotama : Region::Kamiagata;
}

// The place's band: low at the region's south border, high at its north border, linear between
// (the island's ends hold the outer regions' ends): the north is nearer the Khan.
inline float BandKi(const Config& c, float yCm) {
    const Region r = RegionOf(c, yCm);
    const int i = static_cast<int>(r);
    const float south = r == Region::Izuhara ? kSouthM : c.borderM[i - 1];
    const float north = r == Region::Kamiagata ? kNorthM : c.borderM[i];
    float t = north > south ? (yCm / 100.0f - south) / (north - south) : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return c.band[i][0] + (c.band[i][1] - c.band[i][0]) * t;
}

// The Khan's ring: up to khanKi more nearer his place (linear to 0 at the ring's edge).
inline float KhanKi(const Config& c, float xCm, float yCm) {
    if (!c.khan || !(c.khanRadiusM > 0.0f)) return 0.0f;
    const float dx = xCm / 100.0f - c.khanM[0], dy = yCm / 100.0f - c.khanM[1];
    const float d = std::sqrt(dx * dx + dy * dy);
    if (!(d < c.khanRadiusM)) return 0.0f;
    return c.khanKi * (1.0f - d / c.khanRadiusM);
}

// A Mongol-held place near him (Territory.h: occupied, clearing, raided or lost; a freed one adds
// nothing), its fortify level 0..3 and whether it is a fortress.
struct Held {
    float x = 0.0f, y = 0.0f;  // cm
    int fort = 0;
    bool fortress = false;
};

// The nearest held place within fort_radius: `fort` per fortify level, `fortress` more for a
// fortress. 0 out of every one.
inline float FortKi(const Config& c, float xCm, float yCm, const Held* held, int n, int* fortOut = nullptr) {
    if (fortOut) *fortOut = -1;
    const float r = c.fortRadiusM * 100.0f;
    float best = r * r;
    int at = -1;
    for (int i = 0; i < n; ++i) {
        const float dx = held[i].x - xCm, dy = held[i].y - yCm;
        const float d = dx * dx + dy * dy;
        if (d <= best) {
            best = d;
            at = i;
        }
    }
    if (at < 0) return 0.0f;
    const int f = held[at].fort < 0 ? 0 : held[at].fort > 3 ? 3 : held[at].fort;
    if (fortOut) *fortOut = f;
    return c.fort * static_cast<float>(f) + (held[at].fortress ? c.fortress : 0.0f);
}

// A steady -jitter..+jitter by who he is (his object's address: the same while he lives).
inline float JitterKi(const Config& c, uint64_t who) {
    uint64_t h = who * 0x9E3779B97F4A7C15ull;
    h ^= h >> 29;
    h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 32;
    const int span = static_cast<int>(std::lround(c.jitter));
    if (span <= 0) return 0.0f;
    return static_cast<float>(static_cast<int>(h % static_cast<uint64_t>(2 * span + 1)) - span);
}

struct Enemy {
    int level = kLeast;
    Region region = Region::Izuhara;
    float band = 0.0f, cls = 0.0f, fort = 0.0f, khan = 0.0f, jitter = 0.0f;
    int fortLevel = -1;  // the held place's fortify level, -1 in none
};

inline Enemy EnemyLevel(const Config& c, hitskill::Kind kind, float xCm, float yCm, const Held* held, int nHeld,
                        uint64_t who) {
    Enemy e;
    e.region = RegionOf(c, yCm);
    e.band = BandKi(c, yCm);
    const int k = static_cast<int>(kind);
    e.cls = k >= 0 && k < hitskill::kKinds ? c.cls[k] : 0.0f;
    e.fort = FortKi(c, xCm, yCm, held, nHeld, &e.fortLevel);
    e.khan = KhanKi(c, xCm, yCm);
    e.jitter = JitterKi(c, who);
    e.level = Clamp(e.band + e.cls + e.fort + e.khan + e.jitter);
    return e;
}

// --- Ki sense --------------------------------------------------------------------------------

enum class Sense : uint8_t { Even, Up, Down };

inline const char* SenseName(Sense s) {
    return s == Sense::Up ? "UP" : s == Sense::Down ? "DOWN" : "even";
}
inline const char* SenseGlyph(Sense s) { return s == Sense::Up ? "^" : s == Sense::Down ? "v" : "-"; }

// The owner: "an up, down, or - to represent higher ki level, lower ki level, within 10 of ki
// level": more than `even` above is up, more than `even` below is down.
inline Sense SenseOf(const Config& c, int delta) {
    const float d = static_cast<float>(delta);
    return d > c.even ? Sense::Up : d < -c.even ? Sense::Down : Sense::Even;
}

// --- The delta's effect ----------------------------------------------------------------------

// What landed: only a Plain strike is scaled by the delta. Perfect play ignores it (the owner:
// "although you still can if you play perfect"): the perfect parry's and dodge's counters, the
// Iai Flash and the challenge's chain, Mushin's dash, a finisher, an assassination and a jutsu's
// hit keep their own amounts (HitsToKill.h `special` still holds the sure kills on the tough
// classes, as today); and a plain strike within `opening` s of a perfect parry or dodge of his
// attack is not scaled either.
enum class Strike : uint8_t { Plain, Opening, PerfectCounter, Iai, Finisher, Assassination, Jutsu };

inline const char* StrikeName(Strike s) {
    switch (s) {
        case Strike::Plain: return "a plain strike";
        case Strike::Opening: return "a strike in the opening of a perfect parry or dodge";
        case Strike::PerfectCounter: return "a perfect counter";
        case Strike::Iai: return "the Iai";
        case Strike::Finisher: return "a finisher";
        case Strike::Assassination: return "an assassination";
        case Strike::Jutsu: return "a jutsu";
        default: return "?";
    }
}

// Your strike's damage at `delta` (his level minus yours): x`dealt` per 10 above (at least
// dealtLeast), x`dealtDown` per 10 below (at most dealtMost). Destiny 2 scales by the delta to the
// activity's power and caps the help of being above it [public: docs/KI-LEVELS.md]; ours is per
// enemy and continuous.
inline float DealtScale(const Config& c, int delta, Strike s = Strike::Plain) {
    if (s != Strike::Plain || delta == 0) return 1.0f;
    const float tens = static_cast<float>(delta) / 10.0f;
    if (delta > 0) {
        const float v = std::pow(c.dealt, tens);
        return v < c.dealtLeast ? c.dealtLeast : v;
    }
    const float v = std::pow(c.dealtDown, -tens);
    return v > c.dealtMost ? c.dealtMost : v;
}

// His hit's damage on you at `delta`: x`taken` per 10 above (at most takenMost), x`takenDown`
// per 10 below (at least takenLeast). A perfect parry or dodge takes nothing anyway.
inline float TakenScale(const Config& c, int delta) {
    if (delta == 0) return 1.0f;
    const float tens = static_cast<float>(delta) / 10.0f;
    if (delta > 0) {
        const float v = std::pow(c.taken, tens);
        return v > c.takenMost ? c.takenMost : v;
    }
    const float v = std::pow(c.takenDown, -tens);
    return v < c.takenLeast ? c.takenLeast : v;
}

// How many average strikes kill him now: N (HitsToKill.h) over the scale, for the log.
inline float StrikesToKill(int n, float scale) {
    return scale > 0.0f && std::isfinite(scale) ? static_cast<float>(n) / scale : static_cast<float>(n);
}

// --- Drops (docs/KI-LEVELS.md 7; wired in GearGame.cpp OnDeath through KiLevelGame.cpp OnDrop) ---

// A piece he drops: his level, a rarity step (Common -6, Uncommon -3, Rare 0, Epic +3, Legendary
// +6) and -2..+2 by `unit` (0 to 1), at most `cap` + 5 (a chapter's drops stay near its cap, as
// Destiny 2's powerful and pinnacle rewards above the soft cap) and within the gear's 1 to 120.
inline int DropLevel(int enemy, gear::Rarity r, float unit, float cap) {
    const int step = (static_cast<int>(r) - 2) * 3;
    const float u = std::isfinite(unit) ? (unit < 0.0f ? 0.0f : unit >= 1.0f ? 0.999f : unit) : 0.5f;
    const int roll = static_cast<int>(u * 5.0f) - 2;
    float v = static_cast<float>(enemy + step + roll);
    if (std::isfinite(cap) && v > cap + 5.0f) v = cap + 5.0f;
    const int l = static_cast<int>(std::lround(v));
    return l < gear::kLeastLevel ? gear::kLeastLevel : l > gear::kMostLevel ? gear::kMostLevel : l;
}

// --- Ki slots from gear (docs/KI-LEVELS.md 6) -----------------------------------------------

// Whether a dropped `item` carries the Ki-slot perk, by `unit` (0 to 1): an Epic or Legendary
// charm or chest piece (gear::KiSlotFits), at the rarity's chance.
inline bool RollKiSlot(const Config& c, const gear::Item& item, float unit) {
    if (!gear::KiSlotFits(item) || !std::isfinite(unit)) return false;
    const float chance = item.rarity == gear::Rarity::Legendary ? c.slotLegendary : c.slotEpic;
    return unit < chance;
}

// The Ki slots the worn pieces add: one per piece with the perk where it may be, at most
// kMostGearSlots (the satchel's add nothing).
inline int GearKiSlots(const gear::Inventory& inv) {
    int n = 0;
    for (int s = 0; s < gear::kSlots; ++s) {
        const gear::Item& i = inv.equipped[s];
        if (i.Valid() && i.kiSlots && gear::KiSlotFits(i)) ++n;
    }
    return n > kMostGearSlots ? kMostGearSlots : n;
}

// --- What the player reads -------------------------------------------------------------------

// The Equipment page's (and the Inventory page's) line: "Your Ki 34 (gear 32.4, Hara +2); +1 Ki
// slot from your gear". Gender-neutral, no internal names.
inline std::string MenuLine(const Onryo& o, int slots) {
    char b[160];
    char hara[24] = "";
    if (o.haraKi > 0.0f) std::snprintf(hara, sizeof(hara), ", Hara +%.0f", o.haraKi);
    std::snprintf(b, sizeof(b), "Your Ki %d (gear %.1f%s%s)", o.level, o.gearAverage, hara, o.capped ? ", at the cap" : "");
    std::string out = b;
    if (slots > 0) out += "; +" + std::to_string(slots) + " Ki slot" + (slots == 1 ? "" : "s") + " from your gear";
    return out;
}

// The banner when your level changes: "Your Ki: 32 -> 36".
inline std::string ChangeLine(int was, int now) {
    char b[48];
    std::snprintf(b, sizeof(b), "Your Ki: %d -> %d", was, now);
    return b;
}

// Whether Ki sense's marks show now (the owner, 2026-12-18: "ki sense should only work during focused
// hearing so when I put grip on right ear"): with `sense focus` (the default, `on` alone) only while a
// grip holds the focused hearing at the right ear (`focusHand` >= 0: xr::FocusGripHand); `always`;
// never with `off`; and while Reigan's jutsu (the timed cast) lasts, whatever `sense` says. The marks'
// Ki digits over the close ones follow the same rule (they are drawn only with the marks).
inline bool SenseShown(SenseMode mode, bool cast, int focusHand) {
    return cast || mode == SenseMode::Always || (mode == SenseMode::Focus && focusHand >= 0);
}

// A marked enemy close by, for the log (its Ki is written over its mark): "Ki 47: stronger (yours 32)".
inline std::string CloseLine(const Config& c, int his, int mine) {
    const Sense s = SenseOf(c, his - mine);
    char b[64];
    std::snprintf(b, sizeof(b), "Ki %d: %s (yours %d)", his,
                  s == Sense::Up ? "stronger" : s == Sense::Down ? "weaker" : "even", mine);
    return b;
}

// --- The log ---------------------------------------------------------------------------------

inline int Describe(const Enemy& e, char* out, size_t size) {
    char fort[40] = "";
    if (e.fortLevel >= 0) std::snprintf(fort, sizeof(fort), " + held place (fortify %d) %.0f", e.fortLevel, e.fort);
    char khan[32] = "";
    if (e.khan > 0.0f) std::snprintf(khan, sizeof(khan), " + the Khan's ring %.0f", e.khan);
    return std::snprintf(out, size, "Ki %d (%s band %.0f + class %.0f%s%s %+.0f)", e.level, RegionName(e.region), e.band,
                         e.cls, fort, khan, e.jitter);
}

}  // namespace tsv::kilevel
