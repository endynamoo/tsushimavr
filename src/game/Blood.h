#pragma once

// More blood (blood.txt, 2026-12-06). The owner: "Can we increase all blood effects by like
// 150%". On without the file; `blood <x>` sets how much, `off` turns it off. No game or Windows
// code here, so it is tested on its own (tests/blood_selftest.cpp); BloodGame.cpp puts the hooks
// in. build/housekeeping/captures/BLOOD-GASH-RESEARCH-2026-12-06.md has the research.
//
// Three levels (2026-12-18, beta day). The owner: "Let's reduce the blood and offer a bloodless
// mode for streamers", then "This current blood mode will be max blood we will leave it as an
// option". blood.txt's word, read live; the launcher's Blood pick under Play writes it:
//   normal (no file, the default): x1.25: a quarter above the game's own, half of Max; the
//          player's own blood at most 0.30.
//   max: the blood up to 2026-12-17, exactly: x2.5, the player's own at most 0.45.
//   none (or bloodless): no blood anywhere, for streamers: the game's blood scale reads 0 for
//          every reader (as the game's own Blood option does when it is off), and the mod's own
//          blood (the neck sprays) is not started. The Blood option's byte is left as the player
//          set it: the mod's dismemberment needs it on (Dismember.h JudgeVictim), and the prefs
//          writer saves it. Cuts, hits and dismemberment work as ever.
//
// [static, build v1053.9.1110.1020, disassembled 2026-12-06]
//   The game has one blood scale: the float at the start of its blood manager +0x14ACE68
//   (1.0 in the exe; nothing writes it). Every blood effect reads it through one getter,
//   +0x637570, which gives 0 when the player's Blood option (+0x1CF535B, "show_blood") is off:
//   that is how the option hides blood. Its readers (all of them, by the lea of the manager):
//   - the blood request on a model, +0x9D6B30(model, 1, request): the amount (request +0) is
//     multiplied by it, and its two limits (+0x5C, +0x60: how far one request may raise the
//     level) by (scale / 2 + 1 / 2). Every blood on a body or a blade goes through it:
//     ADD_BLOOD (+0x586A60), ..._AT_FIXED_POS (+0x586B80), ..._AT_POS_JOINT (+0x587250 ->
//     +0x586F50), ..._AT_JOINT_OFFSET (+0x586CB0), the blood shot entity (CBloodShot,
//     +0xC3A700), the footstep records (SET_FOOTSTEP_MUD's, person +0x1E58: +0x6A4236), the
//     blood manager's own events (+0x637AA3) and the weapons' blood (+0x782079, +0x7827FF),
//     most through +0x5874D0(actor, 1, request), which also passes it on to his attached
//     things. A model takes it only if its definition has the flag ([+0x48] +0xE1 & 4) and a
//     mask ([+0x48] +0xD0).
//     The request (0x70 bytes): +0 amount, +0x10 the place, +0x20 the radius (FLT_MAX: the
//     whole body), +0x30 a direction, +0x40 and +0x44 two angles (361: none), +0x48 the place
//     is on a joint, +0x50 the actor, +0x58 the joint (-1), +0x5C and +0x60 the limits, +0x64
//     fade with distance from the camera, +0x68 a floor. Mode 0 is mud (SET_MUD_LEVEL), and
//     mud takes blood off: it sends a mode 1 request with a negative amount (x -0.8).
//     A request that adds blood stores a spot (at most 16 per model until the renderer takes
//     them: [record +0x700]), with its radius at spot +0x30 and its amount at +0x58, and
//     raises the level [record +0x714] (at most 1).
//   - SET_BLOOD_LEVEL's model worker +0x9DABF0: the level is multiplied by it.
//   - the particles' expressions +0x745590: opcode 16 pushes it, so an effect made to vanish
//     with the option off spawns or shows by it (which effects use it is in their data).
//   - the GPU particles' frame constant +0x750876 (stored at [+0x498] +0x4A0).
//   - a material constant +0xD168B0 (through +0x99A4C0; its table entry +0x199BA90, name
//     hash 981F3858DA3DF2B3): how the shaders show the blood mask. Not scaled by default
//     (`shader <x>`): what more than 1 does there is not known.
//   The mod multiplies each read where it is used, never the scale itself, so a request that
//   takes blood off is left alone, and with the option off (the scale 0) nothing changes.
//
// What is not reached: blood particle effects whose data does not read the scale (their
// counts and sizes are in the effect files); decals on the ground (no blood decal was found:
// the decal systems are FX_DEFERRED_DECAL_META, FX_TERRAIN_DECAL and DECAL_TRAIL_FACTORY,
// none with a blood amount).

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/Dismember.h"
#include "game/SelfBlood.h"

namespace tsv::blood {

inline constexpr char kName[] = "blood";
// The levels (above). kMax is the 2026-12-06 "increase by 150%", the shipped default until
// 2026-12-18; kNormal halves it (and stays a quarter above the game's own, which read faint in
// VR: the reason for the x2.5). The player's own cap: kSelfMost (SelfBlood.h, 0.45) with Max,
// two thirds of it with Normal.
enum class Mode { Normal, Max, None };
inline constexpr float kNormal = 1.25f;
inline constexpr float kMax = 2.5f;
inline constexpr float kDefault = kNormal;
inline constexpr float kSelfMostNormal = 0.3f;
inline float ModeFactor(Mode m) { return m == Mode::Max ? kMax : kNormal; }
inline float ModeSelfMost(Mode m) { return m == Mode::Max ? kSelfMost : kSelfMostNormal; }
inline const char* ModeName(Mode m) {
    return m == Mode::Max ? "MAX" : m == Mode::None ? "NONE (bloodless)" : "NORMAL";
}
inline constexpr float kMost = 10.0f;
inline constexpr float kWholeBody = 1.0e30f;  // a radius this big is the whole body (FLT_MAX)
inline constexpr float kFaceAbove = 140.0f;   // cm above his feet: his head and face
inline constexpr float kKatanaHand = 0.25f;   // a body's blood passed on to the katana (the hilt)

// A blood request on a blade's model that is not the katana (the tanto, WeaponBlood.h): the
// blade's own (no actor: the gash's spots, the game's blade blood), a body's passed on to it (an
// actor: +0x5874D0 hands Jin's hand's and arm's blood to his attached things, the blade in his
// hand too: its hilt), or neither (not on that blade, or no place).
enum class BladeRequest { None, Own, Hand };
inline BladeRequest BladeRequestKind(bool onBlade, bool hasActor, bool noActor, bool placed) {
    if (!onBlade) return BladeRequest::None;
    if (hasActor) return BladeRequest::Hand;
    if (noActor && placed) return BladeRequest::Own;
    return BladeRequest::None;
}

// --- The game's code, at its place on build v1053.9.1110.1020 --------------------------------

struct Site {
    const char* name;
    uint32_t rva;         // where the pattern starts
    const char* pattern;  // checked there; if not, searched for (and checked as below)
    int32_t hook;         // the hook's place from the pattern's start (-1: none)
    int32_t call;         // its call of the getter (an E8) from the start (-1: none)
    int32_t lea;          // its lea of the blood manager (48 8D 0D) from the start (-1: none)
};

// The getter: cmp byte [option], 0; je; movss xmm0, [rcx]; ret; xorps xmm0, xmm0; ret.
inline constexpr Site kGetter = {"the blood scale's getter", 0x637570,
                                 "80 3D ?? ?? ?? ?? 00 74 05 F3 0F 10 01 C3 0F 57 C0 C3", -1, -1, -1};
// Bloodless (Mode::None): the hook on its movss xmm0, [rcx] and ret (+9, 5 bytes; the je's target,
// the xorps at +0xE, is not touched): rcx pointed at a 0, so every reader gets the scale 0, as
// with the Blood option off. +0x637579.
inline constexpr int32_t kGetterLoad = 9;
// [static, build v1053.9.1110.1020, 2026-12-18] The Blood option's byte has three readers in .text:
// the prefs writer (+0x5548E1), the getter above, and +0x98B050 (movzx eax, [option]; ret), whose
// only caller is a material constant's getter +0xD0ECB0 (its table entry +0x199A208, name hash
// 1D9657AE7682D007, kind 1: a flag, next to the blood constant's kind 3 at +0x199BA90): the shaders'
// "show blood" flag. Bloodless: the hook on its store (mov [rbx], al), +0xD0ECC5, al 0.
inline constexpr Site kShowFlag = {
    "the materials' show-blood flag", 0xD0ECB0,
    "40 53 48 83 EC 20 48 8D 0D ?? ?? ?? ?? 48 8B DA E8 ?? ?? ?? ?? 88 03 48 83 C4 20 5B C3", 0x15,
    0x10, -1};
inline constexpr char kOptionReader[] = "0F B6 05 ?? ?? ?? ?? C3";
// In +0x9D6B30, mode 1: amount *= scale; limit 1 *= scale / 2 + 1 / 2; then the hook, where
// xmm0 is the scale read a third time, about to make limit 2's factor. The hook: +0x9D6C2C.
inline constexpr Site kAmount = {
    "the blood request's amount and limits", 0x9D6BEF,
    "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? F3 0F 59 F8 E8 ?? ?? ?? ?? F3 0F 10 "
    "35 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? F3 0F 59 C6 F3 0F 58 C6 F3 44 0F 59 C8 E8 ?? ?? ?? ?? F3 "
    "0F 59 C6 F3 0F 58 C6 F3 44 0F 59 C0",
    0x3D, 0x38, 0x24};
// In +0x9D6B30, the spot stored: xmm1 is its radius (request +0x20), xmm7 its amount, esi the
// mode. The hook: +0x9D6E5A.
inline constexpr Site kRadius = {
    "the blood spot's radius", 0x9D6E41,
    "0F B6 4B 48 41 8D 43 01 48 8B 53 50 44 8B 43 58 0F 10 43 10 F3 0F 10 4B 20 0F 10 53 30 F3 0F "
    "10 5B 40",
    0x19, -1, -1};
// In +0x9DABF0 (SET_BLOOD_LEVEL's model worker): level *= scale, for mode 1 ...
inline constexpr Site kLevelScale = {"SET_BLOOD_LEVEL's scale", 0x9DAC34,
                                     "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? F3 0F 59 F0 EB ??", -1, 7, 0};
// ... and stored: the hook on movss [rax+0x710], xmm6 (xmm6 the level, edi the mode), +0x9DAC86.
inline constexpr Site kLevel = {
    "SET_BLOOD_LEVEL's store", 0x9DAC7C,
    "8B D7 48 8B CB E8 ?? ?? ?? ?? F3 0F 11 B0 10 07 00 00 C7 80 00 07 00 00 00 00 00 00", 0xA, -1,
    -1};
// The particles' expression opcode 16 (in +0x745590): the hook on its store of xmm0, +0x745A3E.
inline constexpr Site kParticles = {
    "the particles' expressions", 0x745A2A,
    "48 63 DF 48 8D 0D ?? ?? ?? ?? FF C7 89 7D 58 E8 ?? ?? ?? ?? F3 0F 11 44 9C 58", 0x14, 0xF, 3};
// The GPU particles' frame constant: the hook after the call (+0x75087B), xmm0 the scale.
inline constexpr Site kGpu = {
    "the GPU particles' constant", 0x75086E,
    "F3 0F 11 88 8C 04 00 00 E8 ?? ?? ?? ?? 48 8B 87 98 04 00 00 44 0F 28 BC 24 70 04 00 00 F3 0F "
    "11 80 A0 04 00 00",
    0xD, 8, -1};
// The material constant's getter: calls +0x99A4C0 (lea rcx, manager; jmp getter), stores xmm0;
// the hook on the store, +0xD168C5.
inline constexpr Site kShader = {
    "the materials' blood constant", 0xD168B0,
    "40 53 48 83 EC 20 48 8D 0D ?? ?? ?? ?? 48 8B DA E8 ?? ?? ?? ?? F3 0F 11 03 48 83 C4 20 5B C3",
    0x15, 0x10, -1};
inline constexpr char kShaderThunk[] = "48 8D 0D ?? ?? ?? ?? E9 ?? ?? ?? ??";
inline constexpr uint32_t kManager = 0x14ACE68;  // the blood manager; its scale at +0

// --- The settings -------------------------------------------------------------------------------

struct Config {
    bool on = true;
    Mode mode = Mode::Normal;  // normal, max, none (bloodless): the level (above)
    float factor = kDefault;   // the mode's (ModeFactor) unless `blood <x>` or a number
    // Each -1: from `factor` (Resolve).
    float body = -1.0f;       // the amount a request adds to a body or a blade
    float level = -1.0f;      // SET_BLOOD_LEVEL (the scripts' blood on Jin and others)
    float size = -1.0f;       // a spot's radius (default the square root: its area x factor)
    float particles = -1.0f;  // the particles' expressions and the GPU particles' constant
    float shader = -1.0f;     // the materials' constant (default 1: unchanged)
    float blade = -1.0f;      // the mod's own blood on the katana (blade_wipe.txt)
    // 2026-12-07, bout 227 (the owner: the x2.5 "looks wrong on enemies' faces"): a request whose
    // place is this high above his feet (cm; 0: none) is his head or face, and keeps the game's
    // own amount and spot size. Gash.h sends its spots there at the game's own amount too
    // (CalmFace: blood.txt's factor taken back), a normal gash (bout 229).
    float face = kFaceAbove;
    // The owner, the same day: "Jin is a lot bloodier, but his sword isn't". The game's blood on
    // a blade is a spot request with no actor at a place on it (+0x781B70); x2.5 of its amount
    // hardly shows, since the blade's level stops at its limit. Requests within `katana_near` cm
    // of the player's blade get `katana` times the amount and the limits (-1: 2 x factor) and
    // `katana_size` times the spot's radius (-1: factor, the area x6.25 by default).
    // Bout 229: in VR the game sends none (it bloodies the blade only on its own animated
    // kills); gash.txt's katana blood (Gash.h PlanBlade) sends one on each real hit, which these
    // factors then scale.
    float katana = -1.0f;
    float katanaSize = -1.0f;
    float katanaNear = 10.0f;
    // Bout 234 (2026-12-08, the owner: "It's bloodier on the katana HILT"): the game passes a
    // request on a body to the things attached to it (+0x5874D0), the katana in Jin's hand too,
    // with his body as its actor: his hand's and arm's blood lands on the hilt. Those on the
    // katana's model are x`katana_hand` (-1: kKatanaHand), the amount and the limits.
    float katanaHand = -1.0f;
    // Bout 231 (2026-12-08, the owner: "their face still gets a little too bloody"): the head
    // and face requests kept the game's amount, but a character's blood LEVEL is one number for
    // his whole model (the record's +0x710 from SET_BLOOD_LEVEL, +0x714 raised by each request
    // up to its limits), and it shows on his face too. So the level is raised only on Jin:
    // `level` is SET_BLOOD_LEVEL's factor on Jin's model, `level_others` on everyone else's (-1:
    // 1, the game's own); `limits` is how far one request may raise the level of anyone but Jin
    // (-1: 1, the game's own limits; the amount, and so the spots in his blood mask, still x
    // `body`). Jin keeps `body` on both, as before.
    float levelOthers = -1.0f;
    float limits = -1.0f;
    // 2026-12-17, bout 369 (the owner: "I can notice the blood pattern seams on jins arm we need to
    // blend the edges in a bit better"; SelfBlood.h): the player only. `self_most`: the most his
    // blood may reach (0 to 1; 1: as before, no cap). `self_amount`: a request's amount (-1:
    // `body`). `seam`: the share of the blood taken off where the hand's mesh meets the
    // forearm's (0: none), `seam_reach` cm along the arm each way, `seam_at` cm from the wrist.
    // `self_test`: sets his blood to this once, each time the file changes (above `self_most`
    // too, to compare; 0 cleans), for tuning.
    float selfMost = kSelfMostNormal;  // the mode's (ModeSelfMost) unless `self_most <x>`
    float selfAmount = -1.0f;
    float seam = kSeamShare;
    float seamReach = kSeamReach;
    float seamAt = kSeamFromWrist;
    float selfTest = -1.0f;
    bool probe = false;       // logs each scaled request
    bool operator==(const Config& o) const {
        return on == o.on && mode == o.mode && factor == o.factor && body == o.body && level == o.level &&
               size == o.size && particles == o.particles && shader == o.shader &&
               blade == o.blade && face == o.face && katana == o.katana &&
               katanaSize == o.katanaSize && katanaNear == o.katanaNear &&
               katanaHand == o.katanaHand &&
               levelOthers == o.levelOthers && limits == o.limits && probe == o.probe &&
               selfMost == o.selfMost && selfAmount == o.selfAmount && seam == o.seam &&
               seamReach == o.seamReach && seamAt == o.seamAt && selfTest == o.selfTest;
    }
};

struct Factors {
    float body = 1.0f, level = 1.0f, size = 1.0f, particles = 1.0f, shader = 1.0f, blade = 1.0f;
    float face = 0.0f;  // cm above his feet; 0: no face test
    float katana = 1.0f, katanaSize = 1.0f, katanaNear = 0.0f;
    float katanaHand = 1.0f;   // a body's request passed on to the katana (bout 234)
    float levelOthers = 1.0f;  // SET_BLOOD_LEVEL on anyone but Jin
    float limits = 1.0f;       // a request's limits on anyone but Jin
    float selfMost = 1.0f;     // the player's own (SelfBlood.h): the cap; 1 none
    float selfAmount = 1.0f;
    float seam = 0.0f, seamReach = kSeamReach, seamAt = kSeamFromWrist;  // seam 0: none
    // Mode::None: no blood anywhere (the scale read as 0); every factor above 1, the game's own.
    bool none = false;
};

inline Factors Resolve(const Config& c) {
    Factors f;
    if (c.mode == Mode::None) {  // bloodless, `off` or not
        f.none = true;
        return f;
    }
    if (!c.on) {
        return f;
    }
    const auto pick = [](float set, float otherwise) { return set >= 0.0f ? set : otherwise; };
    f.body = pick(c.body, c.factor);
    f.level = pick(c.level, c.factor);
    f.size = pick(c.size, std::sqrt(c.factor));
    f.particles = pick(c.particles, c.factor);
    f.shader = pick(c.shader, 1.0f);
    f.blade = pick(c.blade, c.factor);
    f.face = c.face;
    f.katana = pick(c.katana, 2.0f * c.factor);
    f.katanaSize = pick(c.katanaSize, c.factor);
    f.katanaNear = c.katanaNear;
    f.katanaHand = pick(c.katanaHand, kKatanaHand);
    f.levelOthers = pick(c.levelOthers, 1.0f);
    f.limits = pick(c.limits, 1.0f);
    f.selfMost = c.selfMost;
    f.selfAmount = pick(c.selfAmount, f.body);
    f.seam = c.seam;
    f.seamReach = c.seamReach;
    f.seamAt = c.seamAt;
    return f;
}

// What a request's limits are multiplied by at the game's scale 1 when they are scaled by `k`
// (the game's own rule: x(k / 2 + 1 / 2)). Gash.h CalmFace takes it back on a face.
inline float LimitScale(float k) {
    return k >= 0.0f && std::isfinite(k) ? 0.5f * k + 0.5f : 1.0f;
}

// Whether a place `above` cm over his feet is his head or face (`face` from Resolve; 0 none).
inline bool AtFace(float above, float face) {
    return face > 0.0f && std::isfinite(above) && std::isfinite(face) && above >= face;
}

// blood.txt: words on any line, each optional: the level "normal" (the default), "max" or "none"
// ("bloodless"); "off"; "blood <x>" (or the number alone: 0.1 to 10, default the level's);
// "body <x>", "level <x>", "size <x>", "particles <x>", "shader <x>",
// "blade <x>" (0 to 10 each); "self_most", "self_amount", "seam", "seam_reach", "seam_at" and
// "self_test" <x> (the player's own: Config); "probe". An empty file is the defaults.
inline Config Parse(const std::string& text) {
    Config c;
    size_t at = 0;
    const auto word = [&text, &at](std::string* out) {
        while (at < text.size() && std::strchr(" \t\r\n,;", text[at])) {
            ++at;
        }
        const size_t from = at;
        while (at < text.size() && !std::strchr(" \t\r\n,;", text[at])) {
            ++at;
        }
        *out = text.substr(from, at - from);
        return !out->empty();
    };
    const auto value = [](const std::string& w, float* out) {
        char* end = nullptr;
        const float v = std::strtof(w.c_str(), &end);
        if (w.empty() || end != w.c_str() + w.size() || !std::isfinite(v)) {
            return false;
        }
        *out = v;
        return true;
    };
    const auto limit = [](float v, float lo, float hi) { return std::fmax(lo, std::fmin(hi, v)); };
    std::string w, n;
    float v = 0.0f;
    bool factorSet = false, selfMostSet = false;
    while (word(&w)) {
        for (char& ch : w) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        float* knob = w == "body"        ? &c.body
                      : w == "level"     ? &c.level
                      : w == "size"      ? &c.size
                      : w == "particles" ? &c.particles
                      : w == "shader"    ? &c.shader
                      : w == "blade"     ? &c.blade
                      : w == "katana"    ? &c.katana
                      : w == "katana_size" ? &c.katanaSize
                      : w == "katana_hand" ? &c.katanaHand
                      : w == "level_others" ? &c.levelOthers
                      : w == "limits"    ? &c.limits
                      : w == "self_amount" ? &c.selfAmount
                                         : nullptr;
        // The player's own (SelfBlood.h), each with its range.
        struct Own {
            const char* word;
            float* to;
            float lo, hi;
        };
        const Own owns[] = {{"self_most", &c.selfMost, 0.0f, 1.0f},
                            {"self_test", &c.selfTest, 0.0f, 1.0f},
                            {"seam", &c.seam, 0.0f, 1.0f},
                            {"seam_reach", &c.seamReach, 1.0f, 20.0f},
                            {"seam_at", &c.seamAt, 0.0f, 24.0f}};
        const Own* own = nullptr;
        for (const Own& o : owns) {
            if (w == o.word) own = &o;
        }
        if (own) {
            const size_t back = at;
            if (word(&n) && value(n, &v)) {
                *own->to = limit(v, own->lo, own->hi);
                selfMostSet = selfMostSet || own->to == &c.selfMost;
            } else {
                at = back;
            }
            continue;
        }
        if (w == "face" || w == "katana_near") {
            const size_t back = at;
            if (word(&n) && value(n, &v)) {
                (w == "face" ? c.face : c.katanaNear) = limit(v, 0.0f, 300.0f);
            } else {
                at = back;
            }
        } else if (w == "normal") {
            c.mode = Mode::Normal;
        } else if (w == "max") {
            c.mode = Mode::Max;
        } else if (w == "none" || w == "bloodless") {
            c.mode = Mode::None;
        } else if (w == "off") {
            c.on = false;
        } else if (w == "on") {
            c.on = true;
        } else if (w == "probe") {
            c.probe = true;
        } else if (w == "blood" || w == "factor") {
            const size_t back = at;
            if (word(&n) && value(n, &v)) {
                c.factor = limit(v, 0.1f, kMost);
                factorSet = true;
            } else {
                at = back;
            }
        } else if (knob) {
            const size_t back = at;
            if (word(&n) && value(n, &v)) {
                *knob = limit(v, 0.0f, kMost);
            } else {
                at = back;
            }
        } else if (value(w, &v)) {
            c.factor = limit(v, 0.1f, kMost);
            factorSet = true;
        }
    }
    // The level's numbers, where the file does not give its own.
    if (!factorSet) c.factor = ModeFactor(c.mode);
    if (!selfMostSet) c.selfMost = ModeSelfMost(c.mode);
    return c;
}

// The level a blood.txt holds (no file: Normal), for the launcher's Blood pick.
inline Mode ModeOf(bool exists, const std::string& text) {
    return exists ? Parse(text).mode : Mode::Normal;
}

// blood.txt's text with the level `m` (the launcher's Blood pick): the level words already in it
// (normal, max, none, bloodless) taken out, every other word and line kept as it was, and `m`'s word
// put first (Normal: none, it is the default). Empty when nothing else is left: no file needed.
inline std::string WithMode(const std::string& text, Mode m) {
    std::string kept;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        // Each word of the line, without the level words.
        std::string out;
        size_t i = 0;
        while (i < line.size()) {
            size_t from = i;
            while (i < line.size() && std::strchr(" \t\r,;", line[i])) ++i;
            const std::string gap = line.substr(from, i - from);
            from = i;
            while (i < line.size() && !std::strchr(" \t\r,;", line[i])) ++i;
            std::string w = line.substr(from, i - from);
            std::string lower = w;
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lower == "normal" || lower == "max" || lower == "none" || lower == "bloodless") continue;
            if (!out.empty() || !w.empty()) out += out.empty() ? "" : gap;
            out += w;
        }
        while (!out.empty() && std::strchr(" \t\r,;", out.back())) out.pop_back();
        if (!out.empty()) kept += out + "\n";
    }
    const char* word = m == Mode::Max ? "max\n" : m == Mode::None ? "none\n" : "";
    return word + kept;
}

inline int Describe(const Config& c, char* out, size_t size) {
    if (c.mode == Mode::None) {
        return std::snprintf(out, size,
                             "NONE (bloodless): no blood anywhere: the game's blood scale read as 0 "
                             "by every reader (as with the game's Blood option off), the mod's neck "
                             "sprays not started; hits, cuts and dismemberment as ever");
    }
    if (!c.on) {
        return std::snprintf(out, size, "OFF: the game's own blood");
    }
    const Factors f = Resolve(c);
    return std::snprintf(out, size,
                         "%s x%.2f: a body's or a blade's blood per hit x%.2f (its limits by the "
                         "game's own rule on Jin, x%.2f on others: how far one hit raises a "
                         "whole body's level), SET_BLOOD_LEVEL x%.2f on Jin and x%.2f on others "
                         "(a level is the whole body's, his face's too), a spot's radius x%.2f, the "
                         "particles x%.2f, the materials' constant x%.2f, the mod's katana blood "
                         "(the wipe's strokes) x%.2f; the game's blood on the katana (within %.0f "
                         "cm of the player's blade) x%.2f, its spots' radius x%.2f; a body's "
                         "blood passed on to the katana or the tanto (its hilt) x%.2f; a request at his "
                         "head or face (%.0f cm or more above his feet; 0 none) and its spot at "
                         "the game's own amount%s; only "
                         "while the game's Blood option is on",
                         ModeName(c.mode), c.factor, f.body, f.limits, f.level, f.levelOthers,
                         f.size, f.particles,
                         f.shader, f.blade,
                         f.katanaNear, f.katana, f.katanaSize, f.katanaHand,
                         f.face,
                         c.probe ? "; the probe ON" : "");
}

// The player's own words, in a line of their own.
inline int DescribeOwn(const Config& c, char* out, size_t size) {
    const Factors f = Resolve(c);
    if (c.mode == Mode::None) return std::snprintf(out, size, "your own blood: none (bloodless)");
    if (!c.on) return std::snprintf(out, size, "your own blood: the game's");
    char seam[200];
    if (f.seam > 0.0f) {
        std::snprintf(seam, sizeof(seam),
                      "the seam on each forearm, %.1f cm from the wrist, faded: %.0f%% off there, "
                      "none from %.1f cm along the arm on",
                      f.seamAt, f.seam * 100.0f, f.seamReach);
    } else {
        std::snprintf(seam, sizeof(seam), "the seams on the forearms left as they are (seam 0)");
    }
    char test[64] = "";
    if (c.selfTest >= 0.0f) {
        std::snprintf(test, sizeof(test), "; self_test: set to %.2f now", c.selfTest);
    }
    return std::snprintf(out, size, "your own blood: at most %.2f%s, a request's amount x%.2f; %s%s",
                         f.selfMost, f.selfMost >= 1.0f ? " (no cap)" : "", f.selfAmount, seam,
                         test);
}

// --- The math at each hook ------------------------------------------------------------------------

// The amount site: `amount` (xmm7) is the request's amount times the game's scale, `limit`
// (xmm9) its first limit times (scale / 2 + 1 / 2), and `read` (xmm0) the scale, which the
// game is about to turn into the second limit's factor the same way. Afterwards they are as if
// the scale had been `read * k`. Only for blood being added (a positive amount) with the
// option on (a positive scale): a request that takes blood off (mud) is left alone.
// `kLimits` (Config::limits, bout 231) the limits' own factor: the limits (and the scale the
// second one is made from) as if the scale had been `read * kLimits`, the amount x`k`.
inline bool ScaleRequest(float k, float kLimits, float* amount, float* limit, float* read) {
    if (!(k >= 0.0f) || !std::isfinite(k) || !(kLimits >= 0.0f) || !std::isfinite(kLimits) ||
        (k == 1.0f && kLimits == 1.0f) || !(*amount > 0.0f) || !std::isfinite(*amount) ||
        !(*read > 0.0f) || !std::isfinite(*read) || !std::isfinite(*limit)) {
        return false;
    }
    const float before = 0.5f * *read + 0.5f;
    const float after = 0.5f * *read * kLimits + 0.5f;
    *amount *= k;
    *limit *= after / before;
    *read *= kLimits;
    return true;
}

inline bool ScaleRequest(float k, float* amount, float* limit, float* read) {
    return ScaleRequest(k, k, amount, limit, read);
}

// SET_BLOOD_LEVEL's factor for a model: `level` on Jin's (`jinModel`, 0 when not known),
// `levelOthers` on anyone else's.
inline float LevelFactorFor(uintptr_t model, uintptr_t jinModel, float level, float levelOthers) {
    return jinModel && model == jinModel ? level : levelOthers;
}

// SET_BLOOD_LEVEL's store: mode 1 (blood; 0 is mud) and a level above 0 (not a clean).
inline float ScaleLevel(float level, uint64_t mode, float k) {
    if (mode != 1 || !(level > 0.0f) || !std::isfinite(level) || !(k >= 0.0f) || !std::isfinite(k)) {
        return level;
    }
    return level * k;
}

// A spot's radius: mode 1, blood being added, and a real radius (not the whole body).
inline float ScaleRadius(float radius, uint64_t mode, float amount, float k) {
    if (mode != 1 || !(amount > 0.0f) || !(radius > 0.0f) || !(radius < kWholeBody) ||
        !(k > 0.0f) || !std::isfinite(k)) {
        return radius;
    }
    return radius * k;
}

// The scale as read for the particles and the materials: 0 (the option off) stays 0.
inline float ScaleRead(float read, float k) {
    if (!(read > 0.0f) || !std::isfinite(read) || !(k >= 0.0f) || !std::isfinite(k)) {
        return read;
    }
    return read * k;
}

// --- Finding the sites -----------------------------------------------------------------------------

struct Found {
    uint32_t getter = 0, manager = 0, option = 0;
    uint32_t amount = 0, radius = 0, level = 0, particles = 0, gpu = 0, shader = 0;  // hooks
    uint32_t load = 0, showFlag = 0;  // bloodless's hooks: the getter's load, the materials' flag
};

// `fetch(rva, size)` gives the image's bytes or nullptr; `findAll(pattern, out, max)` the
// places in .text where a pattern matches (up to max), and how many. A site is taken at its
// place on this build, or else at the one place where it matches and its call goes to the
// getter and its lea names the manager. `option` is the Blood option's byte (found by
// Dismember.h's Locate from the prefs writer), which the getter must read.
template <typename Fetch, typename FindAll>
Found Locate(Fetch&& fetch, FindAll&& findAll, uint32_t option) {
    using dismember::Matches;
    using dismember::PatternSize;
    using dismember::Target;
    Found f;
    const auto place = [&](const Site& s, auto&& good) -> uint32_t {
        const size_t n = PatternSize(s.pattern);
        if (n && Matches(fetch(s.rva, n), s.pattern) && good(s.rva)) return s.rva;
        uint32_t at[8] = {};
        const size_t count = findAll(s.pattern, at, 8);
        uint32_t pick = 0;
        for (size_t i = 0; i < count && i < 8; ++i) {
            if (good(at[i])) {
                if (pick) return 0;  // two: not sure which
                pick = at[i];
            }
        }
        return pick;
    };
    const auto calls = [&](uint32_t from) -> uint32_t {
        const uint8_t* b = fetch(from, 5);
        return b && b[0] == 0xE8 ? Target(from, b, 1, 5) : 0;
    };
    const auto names = [&](uint32_t from) -> uint32_t {
        const uint8_t* b = fetch(from, 7);
        return b && b[0] == 0x48 && b[1] == 0x8D && b[2] == 0x0D ? Target(from, b, 3, 7) : 0;
    };
    // The getter, and the option it reads.
    f.getter = place(kGetter, [&](uint32_t at) {
        const uint8_t* b = fetch(at, 7);
        return b && option && Target(at, b, 2, 7) == option;
    });
    if (!f.getter) return f;
    f.option = option;
    f.load = f.getter + kGetterLoad;
    // The materials' show-blood flag: its call goes to a reader of the option's byte.
    if (const uint32_t at = place(kShowFlag, [&](uint32_t at) {
            const uint32_t reader = calls(at + kShowFlag.call);
            const uint8_t* r = reader ? fetch(reader, 8) : nullptr;
            return r && Matches(r, kOptionReader) && Target(reader, r, 3, 7) == option;
        })) {
        f.showFlag = at + kShowFlag.hook;
    }
    // The manager, from the amount site's lea; the site's call goes to the getter.
    const auto good = [&](const Site& s) {
        return [&, s](uint32_t at) {
            if (s.call >= 0 && calls(at + s.call) != f.getter) return false;
            if (s.lea >= 0 && (!f.manager || names(at + s.lea) != f.manager)) return false;
            return true;
        };
    };
    const uint32_t amount = place(kAmount, [&](uint32_t at) {
        return calls(at + kAmount.call) == f.getter && names(at + kAmount.lea) != 0 &&
               names(at + kAmount.lea) == names(at) && calls(at + 7) == f.getter;
    });
    if (amount) {
        f.manager = names(amount + kAmount.lea);
        f.amount = amount + kAmount.hook;
        if (const uint32_t r = place(kRadius, [](uint32_t) { return true; })) {
            // The spot's store is in the same function, after the amount.
            if (r > amount && r - amount < 0x400) f.radius = r + kRadius.hook;
        }
    }
    if (place(kLevelScale, good(kLevelScale))) {
        if (const uint32_t l = place(kLevel, [](uint32_t) { return true; })) f.level = l + kLevel.hook;
    }
    if (const uint32_t p = place(kParticles, good(kParticles))) f.particles = p + kParticles.hook;
    if (const uint32_t g = place(kGpu, good(kGpu))) f.gpu = g + kGpu.hook;
    const uint32_t s = place(kShader, [&](uint32_t at) {
        const uint32_t thunk = calls(at + kShader.call);
        const uint8_t* t = thunk ? fetch(thunk, 12) : nullptr;
        return t && Matches(t, kShaderThunk) && f.manager && Target(thunk, t, 3, 7) == f.manager &&
               Target(thunk + 7, t + 7, 1, 5) == f.getter;
    });
    if (s) f.shader = s + kShader.hook;
    return f;
}

}  // namespace tsv::blood
