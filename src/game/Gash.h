#pragma once

// Sword gashes (gash.txt, 2026-12-06). The owner: "research adding gash impacts from the
// swords". A real hit by a blade (the katana or the tanto; a scabbard's blunt hits never come
// here) leaves a short streak of the game's own blood spots along the blade's path across his
// body, through the point where it met: a harder cut a longer streak, a killing one longer and
// bloodier, a thrust one deep spot. The game draws the spots into his blood mask, on the
// skinned body (lit, lasting, gone with the game's Blood option off). No game or Windows code
// here, so it is tested on its own (tests/gash_selftest.cpp); GashGame.cpp calls the game.
// build/housekeeping/captures/BLOOD-GASH-RESEARCH-2026-12-06.md has the research (option (a)).
//
// [static, build v1053.9.1110.1020, disassembled 2026-12-06]
//   ADD_BLOOD_AT_FIXED_POS: the native's thunk +0xCFC9E0 calls the worker +0x586B80(actor,
//     float amount, float4* place, float radius, float4* direction, float angle1, float angle2,
//     float limit, bool fade, float floor). The thunk's defaults: limit 1.0, fade 1, floor
//     -1/255. The worker builds the 0x70-byte request (Blood.h): +0 amount, +0x10 the place,
//     +0x20 the radius, +0x30 the direction (both read as 16 bytes), +0x40 and +0x44 the
//     angles (361: none), +0x48 not on a joint, +0x58 joint -1, +0x5C and +0x60 the limit, +0x64
//     fade, +0x68 the floor; then the hub +0x5874D0(actor, 1, request): the model [actor+0x2E8]
//     and his attached things get it through +0x9D6B30. A model takes blood only if its
//     definition [model+0x48] has +0xE1 & 4 and a mask +0xD0 (the request checks both first).
//   The game's own calls (the blood manager's events, +0x636610) use radii of 80 to 120 (the
//     world is in cm), amounts 1 to 12, limits 0.3 to 0.8, angle1 180, 270 or -270 with angle2
//     30 to 60, or both 361. So 3 cm is a small spot; what the angles shape is not known.
//   The model's blood record: [model + 0xA0 + mode * 8] (+0x9D8E80, which makes it when
//     missing). Spots waiting for the renderer at +0x700 (at most 16: a request past that is
//     dropped whole), 0x70 bytes each; the level at +0x714: sqrt(level^2 + amount / 9), at
//     least level + floor, at most the limit (and 1).
//   blood.txt (Blood.h) scales every request that goes through +0x9D6B30, so these too: the
//     amount x2.5 and the limit x1.75 by default, and the spot's radius x1.58. The gash sends
//     its radius divided by blood.txt's radius factor, so `radius` here is what is drawn; its
//     amount follows blood.txt (more blood, bloodier gashes).
//
// What is not known yet (the probe's logs and the headset tell): whether a world place on the
// blade's ray (the collision capsule, not the skin) lands on the mesh; what the angles and the
// direction do to a spot's shape; how the level shows.

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/Dismember.h"
#include "game/WeaponBlood.h"

namespace tsv::gash {

inline constexpr char kName[] = "gash";
inline constexpr int kMostSpots = 9;
inline constexpr float kNoAngle = 361.0f;          // the game's "none"
inline constexpr float kFloor = -1.0f / 255.0f;    // the native's own
inline constexpr int kModelSpotsMost = 16;         // per model until the renderer takes them

// --- The game's code, at its place on build v1053.9.1110.1020 --------------------------------

struct Piece {
    const char* name;
    uint32_t rva;
    const char* pattern;  // checked there; if not, searched for (it is unique in .text)
};

inline constexpr Piece kWorker = {
    "ADD_BLOOD_AT_FIXED_POS's worker", 0x586B80,
    "48 8B C4 55 53 57 48 8D 68 B8 48 81 EC 30 01 00 00 0F 29 70 D8 0F 29 78 C8 48 8B 05 ?? ?? ?? "
    "?? 48 33 C4 48 89 45 00 48 8B F9 0F 28 FB 48 8D 4D 90 49 8B D8 0F 28 F1 E8 ?? ?? ?? ?? F3 0F "
    "10 8D 88 00 00 00 4C 8D 44 24 20 48 8B 45 70 33 C9 0F 10 2B"};
// In the worker: the request's amount (xmm6) at +0, the radius (xmm7) at +0x20, angle1 at
// +0x40, angle2 at +0x44, the limit at +0x5C: the arguments' order.
inline constexpr uint32_t kWorkerStoresAt = 0xAD;
inline constexpr char kWorkerStores[] =
    "F3 0F 11 74 24 20 F3 0F 11 7C 24 40 F3 0F 11 5C 24 60 F3 0F 11 54 24 64 F3 0F 11 4C 24 7C";
// In the worker: joint -1 (+0x58), then the call of the hub.
inline constexpr uint32_t kWorkerCallAt = 0xF2;
inline constexpr char kWorkerCall[] = "C7 44 24 78 FF FF FF FF E8 ?? ?? ?? ??";
inline constexpr uint32_t kWorkerCallFrom = 8;  // the E8 in kWorkerCall

inline constexpr Piece kHub = {
    "the blood hub (him and his attached things)", 0x5874D0,
    "40 53 55 56 48 83 EC 30 48 8B D9 49 8B F0 48 8B 89 E8 02 00 00 8B EA E8 ?? ?? ?? ?? 48 8B 03 "
    "48 8B CB FF 50 20"};
inline constexpr uint32_t kHubCallAt = 0x17;  // the E8 to the model's request

inline constexpr Piece kRequest = {
    "the model's blood request", 0x9D6B30,
    "40 53 56 57 48 81 EC 00 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 A0 00 00 00 48 63 "
    "F2 49 8B D8 48 8B F9 85 D2 74 ?? 83 FE 01 0F 85 ?? ?? ?? ?? 48 8B 41 48 F6 80 E1 00 00 00 04"};
// In the request: the record (+0x9D8E80), its spot count +0x700 (at most 16), its level +0x714.
inline constexpr uint32_t kRequestSpotAt = 0x26B;
inline constexpr char kRequestSpot[] =
    "E8 ?? ?? ?? ?? 4C 8B D0 4C 63 98 00 07 00 00 41 83 FB 10 0F 8D ?? ?? ?? ?? 41 0F 2F FA 76 ?? "
    "F3 0F 10 88 14 07 00 00";
// The record's lookup: [model + 0xA0 + mode * 8].
inline constexpr char kLookup[] =
    "40 53 56 57 48 83 EC 70 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 58 48 63 F2 48 8B F9 85 D2 "
    "74 ?? 83 FE 01 0F 85 ?? ?? ?? ?? 48 8B 59 48 F6 83 E1 00 00 00 04 EB ?? 48 8B 59 48 F6 83 E1 "
    "00 00 00 02 0F 84 ?? ?? ?? ?? 48 8B 9B D0 00 00 00 48 85 DB 0F 84 ?? ?? ?? ?? 4C 89 74 24 68 4C "
    "8D 34 F1 49 8B 86 A0 00 00 00";
// SET_BLOOD_LEVEL's model worker +0x9DABF0(model, mode, level) (Blood.h hooks its store): with
// level 0 the game's own clean of a model's blood (the wipe's last stroke).
inline constexpr Piece kSetLevel = {
    "SET_BLOOD_LEVEL's model worker (the clean)", 0x9DABF0,
    "48 89 5C 24 08 57 48 83 EC 30 0F 29 74 24 20 0F 28 F2 48 63 FA 48 8B D9 85 D2 74 ?? 83 FF 01 "
    "0F 85 ?? ?? ?? ?? 48 8B 41 48 F6 80 E1 00 00 00 04 0F 84 ?? ?? ?? ?? 48 83 B8 D0 00 00 00 00"};
inline constexpr uint32_t kNativeThunk = 0xCFC9E0;  // selftest only: its call at +0x7B
inline constexpr uint32_t kNativeCallAt = 0x7B;

// His and his model's fields (the hub's and the request's bytes above).
inline constexpr uint32_t kModelAt = 0x2E8;     // [actor + 0x2E8]
inline constexpr uint32_t kModelDefAt = 0x48;   // [model + 0x48]
inline constexpr uint32_t kDefFlagsAt = 0xE1;   // & 4: takes blood
inline constexpr uint8_t kDefBlood = 4;
inline constexpr uint32_t kDefMaskAt = 0xD0;    // the blood mask, or 0
// A spot on a joint (the request's +0x48 = 1, its joint +0x58): the renderer (+0x9D96B2) places
// it through [entity +0x278] [joint + 1] (a 0x40-byte matrix; joint -1: the entity's root), the
// entity the request's actor or else [model +0x68], and leaves it out when [entity +0xE2] & 8.
inline constexpr uint32_t kModelEntityAt = 0x68;
inline constexpr uint32_t kEntityPaletteAt = 0x278;
inline constexpr uint32_t kEntityFlagsAt = 0xE2;
inline constexpr uint8_t kEntityNoJointSpots = 8;
inline constexpr uint32_t kRecordAt = 0xA8;     // [model + 0xA0 + 1 * 8]: the blood record
inline constexpr uint32_t kRecordSpotsAt = 0x700;
inline constexpr uint32_t kRecordLevelAt = 0x714;
inline constexpr uint32_t kRecordSetAt = 0x710;    // SET_BLOOD_LEVEL's, for the renderer (-1 none)

// --- gash.txt ----------------------------------------------------------------------------------
// Words on any line: "off"; "on"; "probe" (logs each spot: the record's spots and level after
// it); "spots 5" (1 to 9 along the cut); "radius 6" (cm, as drawn at power 1: 0.5 to 30; by power x0.8 to x1.3, a kill x1.2 more); "amount 1" (per
// spot, before blood.txt: 0 to 20); "limit 0.4" (how far one gash may raise his whole body's
// blood level, his face's too: 0 to 1; the mod holds the level there after it); "mark 1" (the
// spot's own limit in his blood mask: how bloody the wound itself may get, 0.05 to 1); "angle 361" and "angle2 361" (the spot's two angles, -361 to 361; 361 is
// none: try 45 or 90); "length 8 26" (cm: the gash at a soft cut and at a hard one, 1 to 60);
// "kill 1.5" (a killing cut: amount x this, length x half as much more: 1 to 4); "power 0"
// (the least DamagePower power for a gash, 0 to 3); "no_wrap" (a straight line, not bent around
// his body); "face 140" (cm above his feet: a spot this high is his head or face, and gets the
// game's own amount, not blood.txt's, 0 none); "no_katana" (no blood on the katana from real
// hits); "katana_amount 0.6" (per spot on the katana, before blood.txt's katana factor: 0 to 5);
// "no_tanto" and "tanto_amount 0.6" the same for the tanto (WeaponBlood.h, 2026-12-08).
struct Config {
    bool on = true;
    bool probe = false;
    int spots = 5;
    // Bout 231 (2026-12-08, the owner: "I didn't notice any gashes on any enemies"): bigger by
    // default (3 cm and 6 to 20 cm before), and the radius by power too; the limit lower (0.6
    // before): it raises his whole body's level, his face's too.
    // Bout 240 (2026-12-08, the owner: "I don't see a head cut or any gashing anywhere"): 6 cm
    // (4 before), and the spot's own limit in his mask (`mark`) apart from `limit` (GashMark).
    float radius = 6.0f;
    float amount = 1.0f;
    float limit = 0.4f;
    float mark = 1.0f;
    float angle = kNoAngle;
    float angle2 = kNoAngle;
    float shortest = 8.0f;
    float longest = 26.0f;
    float kill = 1.5f;
    float power = 0.0f;
    bool wrap = true;
    // A spot this high above his feet (cm; 0: none) is his head or face: it keeps the game's own
    // amount, not blood.txt's (bout 227, the owner: the x2.5 "looks wrong on enemies' faces";
    // Blood.h's `face`). Until bout 229 those spots were left out, so a head cut had no gash.
    float face = 140.0f;
    // The katana's blood (bout 229: the owner saw no more blood on it; the game bloodies the
    // blade only on its own animated kills, so blood.txt's katana factor had nothing to scale):
    // each real hit by the katana puts spots of the game's blood on its model, where it met.
    bool katana = true;
    float katanaAmount = 0.6f;  // 0.4 until bout 234
    // The tanto's blood (2026-12-08): its own hits, by its profile (WeaponBlood.h TantoBlood).
    bool tanto = true;
    float tantoAmount = 0.6f;
    bool operator==(const Config& o) const {
        return on == o.on && probe == o.probe && spots == o.spots && radius == o.radius &&
               amount == o.amount && limit == o.limit && mark == o.mark && angle == o.angle &&
               angle2 == o.angle2 && shortest == o.shortest && longest == o.longest &&
               kill == o.kill && power == o.power && wrap == o.wrap && face == o.face &&
               katana == o.katana && katanaAmount == o.katanaAmount && tanto == o.tanto &&
               tantoAmount == o.tantoAmount;
    }
};

inline Config Parse(const std::string& text) {
    Config c;
    std::string words[64];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 64; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',' || ch == ';') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    // The number after word i, in range, or false (the default stays).
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) return false;
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v) || v < low || v > high) return false;
        *out = v;
        return true;
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off") {
            c.on = false;
        } else if (w == "on") {
            c.on = true;
        } else if (w == "probe") {
            c.probe = true;
        } else if (w == "spots") {
            float v = static_cast<float>(c.spots);
            if (number(i + 1, 1.0f, static_cast<float>(kMostSpots), &v)) c.spots = static_cast<int>(v);
        } else if (w == "radius") {
            number(i + 1, 0.5f, 30.0f, &c.radius);
        } else if (w == "amount") {
            number(i + 1, 0.0f, 20.0f, &c.amount);
        } else if (w == "limit") {
            number(i + 1, 0.0f, 1.0f, &c.limit);
        } else if (w == "mark") {
            number(i + 1, 0.05f, 1.0f, &c.mark);
        } else if (w == "angle") {
            number(i + 1, -kNoAngle, kNoAngle, &c.angle);
        } else if (w == "angle2") {
            number(i + 1, -kNoAngle, kNoAngle, &c.angle2);
        } else if (w == "length") {
            float lo = c.shortest, hi = c.longest;
            if (number(i + 1, 1.0f, 60.0f, &lo)) {
                c.shortest = lo;
                if (number(i + 2, 1.0f, 60.0f, &hi)) c.longest = hi;
                if (c.longest < c.shortest) c.longest = c.shortest;
            }
        } else if (w == "kill") {
            number(i + 1, 1.0f, 4.0f, &c.kill);
        } else if (w == "power") {
            number(i + 1, 0.0f, 3.0f, &c.power);
        } else if (w == "no_wrap") {
            c.wrap = false;
        } else if (w == "face") {
            number(i + 1, 0.0f, 300.0f, &c.face);
        } else if (w == "no_katana") {
            c.katana = false;
        } else if (w == "katana_amount") {
            number(i + 1, 0.0f, 5.0f, &c.katanaAmount);
        } else if (w == "no_tanto") {
            c.tanto = false;
        } else if (w == "tanto_amount") {
            number(i + 1, 0.0f, 5.0f, &c.tantoAmount);
        }
    }
    return c;
}

inline int Describe(const Config& c, char* out, size_t size) {
    if (!c.on) {
        return std::snprintf(out, size, "OFF: no gashes");
    }
    char angle[48];
    if (c.angle == kNoAngle && c.angle2 == kNoAngle) {
        std::snprintf(angle, sizeof(angle), "no angles (round spots)");
    } else {
        std::snprintf(angle, sizeof(angle), "angles %.0f and %.0f", c.angle, c.angle2);
    }
    char power[40] = "";
    if (c.power > 0.0f) std::snprintf(power, sizeof(power), ", from power %.2f", c.power);
    char katana[200];
    char kat[60], tan[60];
    if (c.katana) {
        std::snprintf(kat, sizeof(kat), "the katana %.2f a spot", c.katanaAmount);
    } else {
        std::snprintf(kat, sizeof(kat), "none on the katana (no_katana)");
    }
    if (c.tanto) {
        std::snprintf(tan, sizeof(tan), "the tanto %.2f a spot", c.tantoAmount);
    } else {
        std::snprintf(tan, sizeof(tan), "none on the tanto (no_tanto)");
    }
    std::snprintf(katana, sizeof(katana),
                  "the blade that made the hit bloodied where it met (WeaponBlood.h): %s, %s "
                  "(then blood.txt's katana factor)",
                  kat, tan);
    return std::snprintf(out, size,
                         "ON: %d spot(s) of %.1f cm along a %.0f to %.0f cm cut (by power; a "
                         "killing cut x%.2f amount, longer), amount %.2f each (then blood.txt's), "
                         "his body's level held at %.2f a gash, the wound's own limit %.2f in his "
                         "mask, %s, %s%s; at the game's own amount %.0f cm or more above his "
                         "feet (his head and face; 0 none); %s%s; only with the game's Blood "
                         "option on",
                         c.spots, c.radius, c.shortest, c.longest, c.kill, c.amount, c.limit,
                         c.mark, angle, c.wrap ? "bent around his body" : "a straight line", power,
                         c.face, katana, c.probe ? "; the probe ON" : "");
}

// --- Who gets one --------------------------------------------------------------------------------

enum class Why : uint8_t {
    Gash,
    Off,
    Faulted,
    CodeMissing,
    Jin,
    Ally,
    Horse,
    BloodOff,
    BloodUnknown,
    Weak,
    NoModel,
    NoBlood,
};

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Gash: return "a gash";
        case Why::Off: return "gash.txt says off";
        case Why::Faulted: return "the game's blood code faulted earlier: off until the game restarts";
        case Why::CodeMissing: return "the game's ADD_BLOOD_AT_FIXED_POS was not found (or not as expected)";
        case Why::Jin: return "Jin himself";
        case Why::Ally: return "one of Jin's allies";
        case Why::Horse: return "a horse";
        case Why::BloodOff: return "the player turned the game's Blood option off";
        case Why::BloodUnknown: return "the game's Blood option is not known (its writer was not found)";
        case Why::Weak: return "a softer cut than `power`";
        case Why::NoModel: return "his model was not read";
        case Why::NoBlood: return "his model takes no blood (its definition has no blood flag or mask)";
    }
    return "?";
}

struct Victim {
    bool jin = false;
    bool ally = false;
    bool horse = false;
    int bloodOption = -1;  // -1 not known, 0 off, 1 on
    bool codeFound = true;
    bool faulted = false;
    bool model = true;     // [actor+0x2E8] read
    bool bleeds = true;    // its definition's blood flag and mask
    float power = 1.0f;
};

inline Why Judge(const Config& c, const Victim& v) {
    if (!c.on) return Why::Off;
    if (v.faulted) return Why::Faulted;
    if (!v.codeFound) return Why::CodeMissing;
    if (v.jin) return Why::Jin;
    if (v.ally) return Why::Ally;
    if (v.horse) return Why::Horse;
    if (v.bloodOption == 0) return Why::BloodOff;
    if (v.bloodOption < 0) return Why::BloodUnknown;
    if (!(v.power >= c.power)) return Why::Weak;
    if (!v.model) return Why::NoModel;
    if (!v.bleeds) return Why::NoBlood;
    return Why::Gash;
}

// A blade's blood (PlanBlade) on a hit: every landed hit by the blade, whoever it met
// (bout 231: it waited on the gash's own Judge, so a bear, taken for a horse, or a body whose
// model takes no blood left the blade clean). Not with gash.txt off or that blade's word off
// (`no_katana`, `no_tanto`; Config's katana: the katana by default), the code
// missing or faulted, on Jin, or with the game's Blood option off or not known. `Why::Gash`:
// blood it.
inline Why JudgeBlade(const Config& c, const Victim& v,
                      weapon::BladeId blade = weapon::BladeId::Katana) {
    const bool bladeOn = blade == weapon::BladeId::Katana ? c.katana
                         : blade == weapon::BladeId::Tanto ? c.tanto
                                                           : true;  // no profile: said later
    if (!c.on || !bladeOn) return Why::Off;
    if (v.faulted) return Why::Faulted;
    if (!v.codeFound) return Why::CodeMissing;
    if (v.jin) return Why::Jin;
    if (v.bloodOption == 0) return Why::BloodOff;
    if (v.bloodOption < 0) return Why::BloodUnknown;
    return Why::Gash;
}

// --- Where the spots go ------------------------------------------------------------------------

// The power that makes the shortest gash and the one that makes the longest (DamagePower.h:
// kSoft, a soft cut, and kMost, a hard one).
inline constexpr float kPowerShort = 0.4f;
inline constexpr float kPowerLong = 1.5f;
// Bent around his body only when the point is this far from his upright axis (cm): nearer is
// not a body's side, further is a limb held out (a straight line is as good there).
inline constexpr float kWrapLeast = 4.0f;
inline constexpr float kWrapMost = 35.0f;
inline constexpr float kThrustRadius = 1.5f;  // a thrust's one spot: x the radius
inline constexpr float kThrustAmount = 2.0f;  // and x the amount
inline constexpr float kKillRadius = 1.2f;    // a killing cut's spots: x the radius

struct Cut {
    float at[3] = {};      // where the blade met (world, cm)
    float move[3] = {};    // the blade's motion there (cm/s)
    float blade[3] = {};   // hilt to tip, or all 0 when not known
    float axis[2] = {};    // his upright axis (his feet's x, y)
    bool axisKnown = false;
    float power = 1.0f;    // DamagePower.h Power
    bool killed = false;
    bool thrust = false;
    float radiusFactor = 1.0f;  // blood.txt's spot radius factor, which the game then applies
};

// The place and the direction as the worker reads them: 16 bytes each.
struct alignas(16) Spot {
    float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float dir[4] = {};
    float radius = 0.0f;  // as sent (blood.txt then scales it to `drawn`)
    float drawn = 0.0f;
    float amount = 0.0f;
    float limit = 0.0f;
};

struct Plan {
    int count = 0;
    float radius = 0.0f;  // as drawn (cm), by power
    float along[3] = {};  // the cut's direction on his body (unit), or 0
    float length = 0.0f;  // cm, first spot to last
    float reach = 0.0f;   // 0 at kPowerShort, 1 at kPowerLong
    bool single = false;  // one spot: a thrust, or no direction across him
    bool wrapped = false;
    float levelCap = 0.0f;  // the most his body's level may reach by this gash (HeldLevel)
    const char* why = "";  // why single
};

inline float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float Len3(const float a[3]) { return std::sqrt(Dot3(a, a)); }

inline void Cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

// The cut's direction on his body (a unit vector, with the blade's motion), or false when the
// blade went in along itself. The blade sweeps a plane (its axis and its motion); with his
// body's outward direction there (`normal`, or null) the gash is where that plane meets his
// skin: square to both. When the blade sweeps nearly flat along his skin, the motion along it.
// Without `normal`, the motion without its part along the blade.
inline bool CutDirection(const float move[3], const float blade[3], const float* normal,
                         float out[3]) {
    const float speed = Len3(move);
    if (!std::isfinite(speed) || speed < 1.0e-3f) return false;
    const float bl = Len3(blade);
    const bool hasBlade = std::isfinite(bl) && bl > 1.0e-3f;
    float swept[3] = {};
    float sl = 0.0f;
    if (hasBlade) {
        Cross3(blade, move, swept);
        sl = Len3(swept);
        // Less than about 6 degrees between the blade and its motion: it went in along itself.
        if (!std::isfinite(sl) || sl < 0.1f * bl * speed) return false;
    }
    const float nl = normal ? Len3(normal) : 0.0f;
    float c[3] = {move[0], move[1], move[2]};
    if (normal && std::isfinite(nl) && nl > 1.0e-3f) {
        const float n[3] = {normal[0] / nl, normal[1] / nl, normal[2] / nl};
        float d[3] = {};
        if (hasBlade) Cross3(swept, n, d);
        const float dl = Len3(d);
        // The swept plane at least 30 degrees off his skin: they meet in a clear line.
        if (hasBlade && std::isfinite(dl) && dl > 0.5f * sl) {
            const float sign = Dot3(d, move) < 0.0f ? -1.0f : 1.0f;
            for (int k = 0; k < 3; ++k) out[k] = sign * d[k] / dl;
            return true;
        }
        const float along = Dot3(c, n);
        for (int k = 0; k < 3; ++k) c[k] -= n[k] * along;
    } else if (hasBlade) {
        const float along = Dot3(c, blade) / (bl * bl);
        for (int k = 0; k < 3; ++k) c[k] -= blade[k] * along;
    }
    const float l = Len3(c);
    // Less than a tenth of the motion left: straight into him.
    if (!std::isfinite(l) || l < 0.1f * speed) return false;
    for (int k = 0; k < 3; ++k) out[k] = c[k] / l;
    return true;
}

inline float Clamp01(float v) { return !(v > 0.0f) ? 0.0f : v > 1.0f ? 1.0f : v; }

// The spots for one cut: `out` gets up to kMostSpots. The middle one is the point where the
// blade met; the rest go both ways along the cut, spaced so that the gash's length grows with
// the power, and (with `wrap`) bent back onto a cylinder around his upright axis at the point's
// distance from it, so that the far ends stay on his skin.
inline Plan PlanSpots(const Config& c, const Cut& cut, Spot out[kMostSpots]) {
    Plan p;
    if (!std::isfinite(cut.at[0] + cut.at[1] + cut.at[2])) {
        p.why = "no place";
        return p;
    }
    p.reach = Clamp01((cut.power - kPowerShort) / (kPowerLong - kPowerShort));
    const float k = cut.killed ? c.kill : 1.0f;
    const float factor = cut.radiusFactor > 0.01f && std::isfinite(cut.radiusFactor)
                             ? cut.radiusFactor
                             : 1.0f;
    const float amount = c.amount * (0.75f + 0.5f * p.reach) * k;
    // The spot's own limit in his mask (GashMark): `mark`, not `limit` (bout 240).
    const float limit = std::fmin(1.0f, c.mark);
    p.levelCap = std::fmin(1.0f, c.limit * k);
    // Its width by power too (bout 231): x0.8 at a soft cut to x1.3 at a hard one, a kill x1.2.
    const float radius = c.radius * (0.8f + 0.5f * p.reach) * (cut.killed ? kKillRadius : 1.0f);
    p.radius = radius;
    // His outward direction at the point (level), and its distance from his axis.
    float normal[3] = {};
    float radial = 0.0f;
    if (cut.axisKnown) {
        normal[0] = cut.at[0] - cut.axis[0];
        normal[1] = cut.at[1] - cut.axis[1];
        radial = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1]);
    }
    const bool body = cut.axisKnown && std::isfinite(radial) && radial >= kWrapLeast &&
                      radial <= kWrapMost;
    p.wrapped = body && c.wrap;
    float along[3] = {};
    const bool across = !cut.thrust && CutDirection(cut.move, cut.blade, body ? normal : nullptr, along);
    const auto fill = [&](Spot& s, const float at[3], const float dir[3], float radius, float a) {
        for (int i = 0; i < 3; ++i) {
            s.at[i] = at[i];
            s.dir[i] = dir[i];
        }
        s.at[3] = 1.0f;
        s.dir[3] = 0.0f;
        s.drawn = radius;
        s.radius = radius / factor;
        s.amount = a;
        s.limit = limit;
    };
    if (!across || c.spots <= 1) {
        p.single = true;
        p.wrapped = false;
        p.why = cut.thrust ? "a thrust" : c.spots <= 1 ? "`spots 1`" : "no direction across him";
        // Its direction: into him along the blade (a thrust), or the motion.
        float dir[3] = {cut.move[0], cut.move[1], cut.move[2]};
        const float bl = Len3(cut.blade);
        if (cut.thrust && std::isfinite(bl) && bl > 1.0e-3f) {
            for (int i = 0; i < 3; ++i) dir[i] = cut.blade[i];
        }
        const float dl = Len3(dir);
        for (int i = 0; i < 3; ++i) dir[i] = std::isfinite(dl) && dl > 1.0e-3f ? dir[i] / dl : 0.0f;
        const bool deep = cut.thrust || c.spots > 1;
        p.radius = radius * (deep ? kThrustRadius : 1.0f);
        fill(out[0], cut.at, dir, p.radius, amount * (deep ? kThrustAmount : 1.0f));
        p.count = 1;
        return p;
    }
    for (int i = 0; i < 3; ++i) p.along[i] = along[i];
    const int n = c.spots > kMostSpots ? kMostSpots : c.spots;
    p.length = (c.shortest + (c.longest - c.shortest) * p.reach) * (1.0f + (k - 1.0f) * 0.5f);
    const float step = p.length / static_cast<float>(n - 1);
    for (int i = 0; i < n; ++i) {
        const float s = (static_cast<float>(i) - 0.5f * static_cast<float>(n - 1)) * step;
        float at[3] = {cut.at[0] + along[0] * s, cut.at[1] + along[1] * s, cut.at[2] + along[2] * s};
        if (p.wrapped) {
            const float dx = at[0] - cut.axis[0], dy = at[1] - cut.axis[1];
            const float d = std::sqrt(dx * dx + dy * dy);
            if (std::isfinite(d) && d > 1.0e-3f) {
                at[0] = cut.axis[0] + dx * radial / d;
                at[1] = cut.axis[1] + dy * radial / d;
            }
        }
        fill(out[i], at, along, radius, amount);
    }
    p.count = n;
    return p;
}

// The spots on his head or face: those `face` cm or more above his feet (`feetZ`, the world's
// height of his feet) are sent with the game's own amount: blood.txt multiplies every gash spot
// by `body` (its amount) and its limits by `limitScale` (BloodGame.h OthersLimitScale: x(limits
// / 2 + 1 / 2), 1 by default since bout 231), so they are divided by those here, and drawn the
// size the rest are. Returns how many. With no `face` (0), his feet not known or no factor,
// none. (Bout 229: 5 of 5 left out before, no gash at all.)
inline int CalmFace(Spot spots[], int count, float feetZ, float face, float body,
                    float limitScale) {
    if (!(face > 0.0f) || !std::isfinite(feetZ) || !(body > 0.0f) || !std::isfinite(body)) {
        return 0;
    }
    if (!(limitScale > 0.0f) || !std::isfinite(limitScale)) limitScale = 1.0f;
    int calmed = 0;
    for (int i = 0; i < count; ++i) {
        if (spots[i].at[2] - feetZ >= face) {
            spots[i].amount /= body;
            spots[i].limit /= limitScale;
            ++calmed;
        }
    }
    return calmed;
}

// --- Why bout 240 showed no gash (GashMark) --------------------------------------------------------
//
// The owner, bout 240: "I don't see a head cut or any gashing anywhere". The log sent 13 gashes,
// each "0 -> 5 spot(s) waiting" (so the renderer had taken the last one's: they were applied),
// and his level never moved: "0.480 -> 0.480", "0.492 -> 0.492" on every one of them; it moved
// only when it was under the gash's limit ("nan -> 0.400"; before bout 231, limit 0.6:
// "0.367 -> 0.600"). [static, build v1053.9.1110.1020] The request +0x9D6B30 clamps what a spot
// may raise to its limits: the level +0x714 to max(limits) (+0x9D6E10: minss with them, then
// maxss with the old level, so never lower), and the spot it stores carries them to the
// renderer (+0x9D6EB5: limit1 - limit2 and limit2 at the spot's +0x60/+0x64; +0x9D9875 copies
// them into the GPU's 0x34-byte spot) as the cap of what it adds to his mask. The game's own hit
// blood (its blood manager's spots of 80 to 120 cm, "N request(s) on others" in blood.txt's
// lines) had already raised his whole mask to about 0.5, so a gash capped at 0.4 drew nothing
// new: the spots were applied, but under what was there.
//
// So the spot's own limit is `mark` (1 by default: the wound may get as bloody as blood gets),
// and his body's level, which the request raises by the same limit, is held after the gash at
// most where `limit` (0.4) would have let it go (HeldLevel): the level stays as before bout 240,
// only the wound shows. The level is not read by the renderer (only SET_BLOOD_LEVEL's +0x710 is,
// +0x9D99D9), so holding it changes no other blood on him.

// The level to write back after a gash: NAN when it may stay as it is. `before` (NAN: no record
// before), `after` what the request left, `cap` the most this gash may raise it to (Plan
// levelCap): never above max(before, cap), never below `before`.
inline float HeldLevel(float before, float after, float cap) {
    if (!std::isfinite(after)) return NAN;
    const float was = std::isfinite(before) ? before : 0.0f;
    const float most = std::fmax(was, std::isfinite(cap) ? cap : 0.0f);
    return after > most + 1.0e-4f ? most : NAN;
}

// Whether a spot of this limit adds anything where his blood already is at `level` (his body's
// level, the least of his mask where the game's own whole-body blood went): the bout 240 test.
inline bool MarkShows(float limit, float level) {
    return !std::isfinite(level) || limit > level + 0.02f;
}

// --- The katana's blood ----------------------------------------------------------------------------
//
// The game's blood on a blade is a spot request on the weapon's model with no actor (+0x781B70 ->
// +0x9D6B30; Blood.h), and blood.txt scales those by its `katana` factor. In VR the real hits are
// the mod's, and the game bloodies the blade only on its own animated kills, so bout 229 had none
// ("0 on the katana scaled"). So each real hit by the katana sends its own requests, the same
// way. They add up hit by hit in its blood mask (the game's record) until the game's drying
// (+0x637960: a whole-model request with a negative amount, a little every frame) or the wipe
// (blade_wipe.txt: WipeStrip, then SET_BLOOD_LEVEL 0) takes them off.
//
// Bout 234 (2026-12-08, the owner: "It's bloodier on the katana HILT. We also need to increase the
// blood on the katana BLADE"). Two causes [static, build v1053.9.1110.1020]:
// - The spots were sent as WORLD places at the hit, and the renderer takes them later (+0x9D95E0,
//   once a frame) against the blade where it is THEN: in a swing the blade has moved on by a
//   frame's travel (tens of cm at the tip, little at the hand), so the spots near the tip fell
//   beside it. A spot "on a joint" (request +0x48 = 1, joint +0x58) is placed by the renderer
//   through that joint's matrix at the time it draws ([entity +0x278][joint + 1], the entity
//   [model +0x68] when the request has no actor; joint -1: the entity's root): it stays on the
//   blade however fast it swings. So the spots now go in the katana's own frame (BladeLocal).
// - All of them gathered where it met, clamped at 97% (the log: "at 97% of the blade" on almost
//   every hit), a few cm apart: one small patch near the tip. Now they spread along the blade from
//   20% to 100% of it from the guard, drawn toward the cutting part (Spread).
// - The hilt's own blood is not the mod's spots: the game passes a request on Jin's body to his
//   attached things (+0x5874D0), the katana in his hand too, with Jin as its actor: his hand's
//   and arm's blood reached the hilt (Blood.h `katana_hand` scales and counts those).

// Since 2026-12-08 (the owner: "The tanto blade also needs to get bloody ... build it in the
// weapon system class"): the blade's shape - its points, guard and tip along its Z, the spread,
// the focus, spots, radius and limit - is its profile in the weapon system (WeaponBlood.h), and
// PlanBlade bloodies whichever blade made the hit by its profile: the katana's (as before, the
// names below are its numbers) or the tanto's.
using weapon::BladeId;
using weapon::BladeLocal;
using weapon::BloodProfile;
using weapon::FrameKind;
using weapon::FrameName;
using weapon::kMeasuredSlack;
using weapon::ToLocal;
using weapon::ToWorld;

// The katana's, along the sword's Z (its prop joint's frame, HeldBlade.h Katana / BladeTouch.h
// kAlong): realhit's first point (on the handle) kSwordFromZ, its last kSwordToZ, the guard at
// kGuardZ and the tip at kTipZ (weapon::KatanaBlood()).
inline constexpr float kSwordFromZ = 5.0f;
inline constexpr float kSwordToZ = 85.0f;
inline constexpr float kGuardZ = 9.0f;
inline constexpr float kTipZ = 85.6f;

inline constexpr int kMostBladeSpots = weapon::kMostBloodSpots;
inline constexpr int kBladeSpots = 6;       // the katana: a hit that does not kill (4 until bout 234)
inline constexpr float kBladeFrom = 0.2f;   // of the blade from the guard: the first spots
inline constexpr float kBladeTo = 1.0f;     // the tip
inline constexpr float kBladeFocus = 0.68f; // the cutting part (monouchi), of the blade from the guard
inline constexpr float kBladePull = 0.15f;  // how far each spot is drawn toward the focus
inline constexpr float kBladeRadius = 4.0f; // cm sent (blood.txt's katana_size then; 3 until bout 234)
inline constexpr float kBladeLimit = 0.5f;  // how far one spot raises its level (0.3 until bout 234)
inline constexpr float kSameFrameCm = 12.0f;

// The katana's profile (the tests hold these names to it).
inline const BloodProfile& Katana() {
    static const BloodProfile p = weapon::KatanaBlood();
    return p;
}

inline float BladeZ(float share, const BloodProfile& p = Katana()) { return weapon::BladeZ(p, share); }
inline float PointShare(float z, const BloodProfile& p = Katana()) { return weapon::PointShare(p, z); }
inline float BladeFocus(float met, bool thrust, const BloodProfile& p = Katana()) {
    return weapon::BladeFocus(p, met, thrust);
}
inline void Spread(int n, float focus, float* out, const BloodProfile& p = Katana()) {
    weapon::Spread(p, n, focus, out);
}
using weapon::BladeWeight;

// Whether gash.txt bloodies this blade, and its amount a spot (`no_katana`, `katana_amount`;
// `no_tanto`, `tanto_amount`); and the word that turned it off.
inline bool BladeOn(const Config& c, BladeId b) {
    return b == BladeId::Katana ? c.katana : b == BladeId::Tanto ? c.tanto : false;
}
inline float BladeAmountOf(const Config& c, BladeId b) {
    return b == BladeId::Katana ? c.katanaAmount : b == BladeId::Tanto ? c.tantoAmount : 0.0f;
}

struct BladeCut {
    float at[3] = {};     // where it met him (world, cm)
    float hilt[3] = {};   // realhit's first blade point (the profile's fromZ)
    float blade[3] = {};  // from it to its last (toZ)
    float move[3] = {};   // its motion there
    float power = 1.0f;
    bool killed = false;
    bool thrust = false;
};

struct BladePlan {
    int count = 0;
    float share = NAN;     // where on the blade it met: 0 the guard, 1 the tip (NAN: not on it)
    float focus = NAN;     // where the spots gather most
    float z[kMostBladeSpots] = {};  // each spot's Z along the blade (for its own frame)
    BloodProfile blade;    // the profile used, fitted to the measured blade (FitBlade)
    const char* why = "";  // why none
};

// The spots for one hit on a blade's model (by its profile `prof`, the katana's by default): up
// to its spots (killSpots for a kill) in `out`, spread along the blade (Spread), each at its world
// place on realhit's blade (its Z in `z` too), the ones at the cutting part with more
// (BladeWeight). A killing hit: more spots, x`kill` the amount and the limit.
inline BladePlan PlanBlade(const Config& c, const BladeCut& cut, Spot out[kMostBladeSpots],
                           const BloodProfile& prof = Katana()) {
    BladePlan p;
    p.blade = prof;
    if (!BladeOn(c, prof.id)) {
        p.why = prof.id == BladeId::Katana ? "no_katana"
              : prof.id == BladeId::Tanto  ? "no_tanto"
                                           : "gash.txt has no word for it";
        return p;
    }
    if (!(BladeAmountOf(c, prof.id) > 0.0f)) {
        p.why = prof.id == BladeId::Katana ? "katana_amount 0" : "tanto_amount 0";
        return p;
    }
    const float length = Len3(cut.blade);
    const float least = std::fmin(10.0f, 0.4f * (prof.toZ - prof.fromZ));
    if (!std::isfinite(length) || length < least ||
        !std::isfinite(cut.hilt[0] + cut.hilt[1] + cut.hilt[2])) {
        p.why = "the blade not known";
        return p;
    }
    const BloodProfile b = weapon::FitBlade(prof, length);
    p.blade = b;
    const float met = weapon::MetShare(b, cut.hilt, cut.blade, cut.at);
    p.share = met;
    p.focus = weapon::BladeFocus(b, met, cut.thrust);
    const float k = cut.killed ? c.kill : 1.0f;
    const float reach = Clamp01((cut.power - kPowerShort) / (kPowerLong - kPowerShort));
    const float amount = BladeAmountOf(c, b.id) * (0.75f + 0.5f * reach) * k;
    const float limit = std::fmin(1.0f, b.limit * k);
    int n = cut.killed ? b.killSpots : b.spots;
    n = n < 1 ? 1 : n > kMostBladeSpots ? kMostBladeSpots : n;
    float shares[kMostBladeSpots];
    weapon::Spread(b, n, p.focus, shares);
    float dir[3] = {cut.move[0], cut.move[1], cut.move[2]};
    float dl = Len3(dir);
    if (!std::isfinite(dl) || dl < 1.0e-3f) {
        for (int i = 0; i < 3; ++i) dir[i] = cut.blade[i];
        dl = length;
    }
    for (int i = 0; i < n; ++i) {
        const float z = weapon::BladeZ(b, shares[i]);
        const float t = weapon::PointShare(b, z);
        Spot& o = out[i];
        for (int a = 0; a < 3; ++a) {
            o.at[a] = cut.hilt[a] + cut.blade[a] * t;
            o.dir[a] = dir[a] / dl;
        }
        o.at[3] = 1.0f;
        o.dir[3] = 0.0f;
        o.radius = b.radius;
        o.drawn = b.radius;
        o.amount = amount * BladeWeight(shares[i], p.focus);
        o.limit = limit;
        p.z[i] = z;
    }
    p.count = n;
    return p;
}

// --- The blade's own frame (WeaponBlood.h): the katana's by default -------------------------------

inline BladeLocal LocateBlade(const float root[16], const float from[3], const float to[3],
                              const BloodProfile& p = Katana()) {
    return weapon::LocateBlade(p, root, from, to);
}
inline bool LocalAt(const BladeLocal& b, float z, float out[3], const BloodProfile& p = Katana()) {
    return weapon::LocalAt(p, b, z, out);
}
using weapon::LocalAxis;

// --- Wiping it (blade_wipe.txt, BladeWipe.h) ------------------------------------------------------
//
// The game takes blood off a model with a request of a NEGATIVE amount [static]: +0x9D6B30 then
// stores the spot all the same (+0x9D6D87 with a record) and lowers the level by the request's
// floor (+0x9D6E22: level += min(floor, 0)); the drying (+0x637960) does it to the whole model a
// little every frame, mud (x -0.8) at once. So each strip of the wipe is such a spot where the
// hand passes on the blade, and the last stroke is the game's own clean, SET_BLOOD_LEVEL 0
// (+0x9DABF0(model, 1, 0): the record's set level +0x710 and its level +0x714 to 0, its waiting
// spots dropped, the model queued; the renderer +0x9D99D9 then sets the whole mask to it).

inline constexpr float kStripRadius = 7.0f;   // cm: about the palm's width, and the blade's
inline constexpr float kStripAmount = 2.0f;   // taken by a fast strip (a slow one less; 1 until bout 240)
inline constexpr float kStripLevel = 0.12f;   // the level a fast strip takes (never below 0)

struct Strip {
    float amount = 0.0f;  // negative
    float floor = 0.0f;   // negative or 0: the level's drop
    float radius = kStripRadius;
};

// One strip at `strength` (0 to 1, BladeWipe.h Wiper::stripStrength) on a blade at `level`.
inline Strip WipeStrip(float strength, float level) {
    Strip s;
    const float k = Clamp01(strength);
    s.amount = -kStripAmount * k;
    const float have = std::isfinite(level) && level > 0.0f ? level : 0.0f;
    s.floor = -std::fmin(have, kStripLevel * k);
    return s;
}

// --- Finding the code -----------------------------------------------------------------------------

struct Found {
    uint32_t worker = 0, hub = 0, request = 0;
    uint32_t setLevel = 0;  // kSetLevel, or 0: the wipe's strips only, no clean at its end
    bool record = false;  // the record's layout (+0xA8, +0x700, +0x714) as expected: the probe reads it
    bool ok() const { return worker && hub && request; }
};

// `fetch(rva, size)` gives the image's bytes or nullptr; `find(pattern)` the only match's rva in
// .text, or 0. The worker at its place or by its signature, with its stores in the order above;
// the hub and the request through its calls, each with its own bytes; the record's layout
// through the request's call of the lookup.
template <typename Fetch, typename Find>
Found Locate(Fetch&& fetch, Find&& find) {
    using dismember::Matches;
    using dismember::PatternSize;
    using dismember::Target;
    Found f;
    const auto check = [&](uint32_t at, const char* pattern) {
        const size_t n = PatternSize(pattern);
        return n && Matches(fetch(at, n), pattern);
    };
    const auto calls = [&](uint32_t from) -> uint32_t {
        const uint8_t* b = fetch(from, 5);
        return b && b[0] == 0xE8 ? Target(from, b, 1, 5) : 0;
    };
    f.setLevel = check(kSetLevel.rva, kSetLevel.pattern) ? kSetLevel.rva : find(kSetLevel.pattern);
    uint32_t worker = check(kWorker.rva, kWorker.pattern) ? kWorker.rva : find(kWorker.pattern);
    if (!worker || !check(worker + kWorkerStoresAt, kWorkerStores) ||
        !check(worker + kWorkerCallAt, kWorkerCall)) {
        return f;
    }
    const uint32_t hub = calls(worker + kWorkerCallAt + kWorkerCallFrom);
    if (!hub || !check(hub, kHub.pattern)) return f;
    const uint32_t request = calls(hub + kHubCallAt);
    if (!request || !check(request, kRequest.pattern)) return f;
    f.worker = worker;
    f.hub = hub;
    f.request = request;
    if (check(request + kRequestSpotAt, kRequestSpot)) {
        const uint32_t lookup = calls(request + kRequestSpotAt);
        f.record = lookup && check(lookup, kLookup);
    }
    return f;
}

}  // namespace tsv::gash
