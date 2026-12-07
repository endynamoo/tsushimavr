#pragma once

// Steady render (steady_render.txt, docs/STEADY-RENDER.md): the game's cutscene quality
// boost stays off while the view is in Jin's eyes, and the mod's own distance boosts are
// capped in big story battles. No game or Windows code here, so the logic can be tested on
// its own.
//
// The boost: the game's cutscenes ("polycuts") come with environment volumes whose
// parameters are blended by the game's camera into one set of 353 values (the names are
// at +0x181E2D0, and their notes say which are for polycuts). Some of them raise the
// quality: DOF_HIGH_QUALITY, TERRAIN_POM_QUALITY ("0 is the expected value during
// gameplay"), TERRAIN_CLOSEUP_MODE, FUR_SHELL_COUNT_MAX, LOD_ADJUST_ACTORS ("LOD multiplier
// for polycut actors") and LOD_ADJUST_LIGHTS. +0x61B5A0 blends the set and then copies it
// to its owner at +0x110, 0x20 bytes for each: the value (up to 16 bytes) at +0, the
// parameter's number at +0x10 and its type at +0x14. The hook is right after that copy,
// so whatever reads the set later reads the gameplay values.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace tsv::steady {

// `cmp byte ptr [rdi+0x1CC], 0` right after the copy loop; rdi is the set's owner.
inline constexpr uintptr_t kBlendDoneOffset = 0x61B8DB;
inline constexpr uint8_t kBlendDoneBytes[7] = {0x80, 0xBF, 0xCC, 0x01, 0x00, 0x00, 0x00};
// For a port: unique in 1110.1020, 24 bytes before the hook (the copy's two stores, the
// count and the loop's jump): 0F 11 84 38 10 01 00 00 0F 11 8C 38 20 01 00 00 81 FE 61 01
// 00 00 75 ?? 80 BF CC 01 00 00 00
inline constexpr uintptr_t kNamesTable = 0x181E2D0;  // const char* for each parameter

inline constexpr size_t kResult = 0x110;  // the blended set, in its owner
inline constexpr size_t kEntry = 0x20;
inline constexpr size_t kIdAt = 0x10;
inline constexpr size_t kTypeAt = 0x14;
inline constexpr int kCount = 0x161;  // 353
inline constexpr size_t kResultBytes = kEntry * kCount;

enum Type : int32_t { Float = 0, Vector = 1, Oid = 2, Bool = 3, Rgb = 4, Int = 5 };

// Parameter numbers (the order of the name table).
enum Id : int {
    kNearClip = 5,  // View::SetNear's value (ViewNear.h handles the mod's views)
    kDofFocusDepth = 25,
    kDofRadius = 26,  // 0 in play (the exe's default): no depth of field
    kTerrainPomQuality = 290,
    kFurShellCountMax = 291,
    kTerrainCloseupMode = 292,
    kLodAdjustActors = 297,
    kLodAdjustLights = 298,
    kDofHighQuality = 320,
};

enum class How { Set, AtMost };

struct Pin {
    int id;
    Type type;
    How how;
    float value;  // a Bool's is 0 or 1
};

// The gameplay values: the exe's defaults (+0x181F9F0, 24 bytes each). Not pinned on
// purpose: LOD_ADJUST (world volumes use it in play too) and LOD_IGNORE_PC ("to ensure that
// all expected assets are on screen in missions").
inline constexpr Pin kPins[] = {
    {kDofHighQuality, Bool, How::Set, 0.0f},
    {kTerrainPomQuality, Float, How::AtMost, 0.0f},
    {kTerrainCloseupMode, Bool, How::Set, 0.0f},
    {kFurShellCountMax, Float, How::AtMost, 16.0f},
    {kLodAdjustActors, Float, How::Set, 1.0f},
    {kLodAdjustLights, Float, How::Set, 1.0f},
};
inline constexpr int kPinCount = static_cast<int>(sizeof(kPins) / sizeof(kPins[0]));

// In Jin's eyes, whatever steady_render.txt says (docs/CUTSCENE-FLICKER.md): a cutscene's
// depth of field is focused for the game's shot camera (DOF_FOCUS_DEPTH, the subject's
// distance from that camera) and changes at each of its cuts, so from his eyes near things
// went soft or sharp shot by shot. DOF_RADIUS 0 is play's: no depth of field.
// cutscene_dof.txt keeps the game's.
inline constexpr Pin kEyePins[] = {
    {kDofRadius, Float, How::Set, 0.0f},
};
inline constexpr int kEyePinCount = static_cast<int>(sizeof(kEyePins) / sizeof(kEyePins[0]));

// Whether the gameplay values are forced now. Only in a cutscene with the view in Jin's
// eyes: on the screen (the theater) the game's own camera shows the cutscene, and its
// boost is allowed. In play nothing is changed: no cutscene volume is there to undo.
inline bool Force(bool on, bool cutscene, bool inEyes) { return on && cutscene && inEyes; }

// An entry of the set is what it should be: its own number, and the expected type.
inline bool EntryIs(const uint8_t* set, int id, Type type) {
    if (id < 0 || id >= kCount) return false;
    const uint8_t* e = set + static_cast<size_t>(id) * kEntry;
    int32_t gotId = 0, gotType = 0;
    std::memcpy(&gotId, e + kIdAt, 4);
    std::memcpy(&gotType, e + kTypeAt, 4);
    return gotId == id && gotType == type;
}

// The set looks like one: spot checks of numbers across it, so a wrong pointer is left alone.
inline bool LooksLikeSet(const uint8_t* set) {
    constexpr int kSpots[] = {0, 1, 100, 200, 300, kCount - 1};
    for (int id : kSpots) {
        int32_t got = -1;
        std::memcpy(&got, set + static_cast<size_t>(id) * kEntry + kIdAt, 4);
        if (got != id) return false;
    }
    return true;
}

struct Applied {
    int changed = 0;     // values written
    uint32_t mask = 0;   // bit i: kPins[i] was changed
    int skipped = 0;     // entries that were not as expected
};

// Writes `pins` into `set` (the 353 entries). Values already at the wanted value are not
// written.
inline Applied ApplyPins(uint8_t* set, const Pin* pins, int count) {
    Applied out;
    for (int i = 0; i < count; ++i) {
        const Pin& p = pins[i];
        if (!EntryIs(set, p.id, p.type)) {
            ++out.skipped;
            continue;
        }
        uint8_t* v = set + static_cast<size_t>(p.id) * kEntry;
        if (p.type == Bool) {
            const uint8_t want = p.value != 0.0f ? 1 : 0;
            if ((v[0] != 0) != (want != 0)) {
                v[0] = want;
                ++out.changed;
                out.mask |= 1u << i;
            }
            continue;
        }
        float now = 0.0f;
        std::memcpy(&now, v, 4);
        float want = now;
        if (p.how == How::Set) {
            want = p.value;
        } else if (!(now <= p.value)) {  // also NAN
            want = p.value;
        }
        if (want != now) {
            std::memcpy(v, &want, 4);
            ++out.changed;
            out.mask |= 1u << i;
        }
    }
    return out;
}

// The gameplay values (kPins).
inline Applied Apply(uint8_t* set) { return ApplyPins(set, kPins, kPinCount); }

// The eye pins (kEyePins): in a cutscene in Jin's eyes unless `keepGame` (cutscene_dof.txt).
inline bool ForceEye(bool keepGame, bool cutscene, bool inEyes) {
    return !keepGame && cutscene && inEyes;
}

// Bytes of a value of each type that mean something (the rest of the 16 may be stale).
inline size_t ValueBytes(int32_t type) {
    switch (type) {
        case Float: case Int: return 4;
        case Bool: return 1;
        case Oid: return 8;
        case Vector: case Rgb: return 16;
        default: return 0;
    }
}

// For the log: the parameters whose value in `now` differs from `before` (the last set seen
// in play). Up to `most` numbers in `out`; returns how many differ in all.
inline int Differs(const uint8_t* now, const uint8_t* before, int* out, int most) {
    int n = 0;
    for (int id = 0; id < kCount; ++id) {
        const uint8_t* a = now + static_cast<size_t>(id) * kEntry;
        const uint8_t* b = before + static_cast<size_t>(id) * kEntry;
        int32_t type = -1;
        std::memcpy(&type, a + kTypeAt, 4);
        const size_t bytes = ValueBytes(type);
        if (bytes && std::memcmp(a, b, bytes) != 0) {
            if (n < most) out[n] = id;
            ++n;
        }
    }
    return n;
}

// --- Big story battles: the mod's own distance boosts ---------------------------------------
//
// shadow_distance.txt and grass_detail.txt multiply the game's own distances (2x and 4x by
// default). In a big story battle (intro_horde.txt's "big battle") they are capped, so the
// far burning ships and the horde do not pay for them too. steady_render.txt holds the two
// caps: "<shadow> <grass>", 1 is the game's own. Without numbers, the defaults.
inline constexpr float kBigShadowCap = 1.0f;
// 3, not 2, since bout 229: the cap's shrink was seen (35 m to 18 m of ring); 3 draws it in by
// 9 m, and FoliageLayers.h's MaskClock makes it while the head turns.
inline constexpr float kBigGrassCap = 3.0f;

struct Caps {
    float shadow = kBigShadowCap;
    float grass = kBigGrassCap;
};

// A cap from 1 to 4, or the default for anything else (NAN too).
inline float ValidCap(float cap, float fallback) {
    return cap >= 1.0f && cap <= 4.0f ? cap : fallback;
}

// The scale to use: the player's, at most the cap while `capped`. A scale of 1 or less
// (the game's own, or shadows drawn nearer) is never raised.
inline float CapScale(float scale, bool capped, float cap) {
    if (!capped) return scale;
    return scale > cap ? cap : scale;
}

}  // namespace tsv::steady
