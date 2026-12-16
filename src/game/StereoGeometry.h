#pragma once

// Native stereo, workstream B (docs/NATIVE-STEREO.md B12-B): the right eye's geometry and the
// per-eye projection. Pure helpers, tested in tests/stereo_geometry_selftest.cpp; the hooks
// are in StereoGeometryGame.cpp. Every word is off by default, and nothing here runs without
// native_stereo.txt `on` (the AER path never reaches it).
//
// Words (native_stereo.txt, each on its own line, as B11's):
//   sky_query=1    the right eye's sun and moon occlusion query without the eye offset (B12-B.1)
//   eye_frustum=1  each eye rendered with its own off-axis frustum, not the union (B12-B.6)
//   occlusion_own=1  the CPU occlusion cull reads its own eye's depth read-back (B12-B.5)
//   fade_keep=1    object fades do not end at our own history_cut= camera cut (B12-B.4)
//   occlusion_off=1  pair ticks cull without the depth read-back: no CPU occlusion in either
//                    eye, so both eyes draw the same objects (B12-E)
//   lod_eye=left   both renders of a pair tick test occlusion with the LEFT eye's depth and the
//                  camera that drew it (lod_eye=own: each eye its own, paired), B12-F;
//                  lod_eye=right: both renders test the SAME depth with the SAME camera (the
//                  last right eye's), so both eyes get one verdict (B13-radius)
//   lod_scale=x    the main camera's own LOD distance scales (+0x688, +0x68C, +0x690) times x
//                  (0.5 to 8; 1 = the game's), B12-F; 8 since 2026-12-15 (far flicker)
//   lod_at=write   lod_scale= applied where the game writes the scales (+0x808C90's end), so every
//                  reader in a render sees it (the default since 2026-12-16, fix/fg-pingpong-all);
//                  lod_at=occlusion applies it at the occlusion's camera, as before ("Far flicker:
//                  FG or LOD, 2026-12-15"). Either way the right render of a pair tick gets the left
//                  render's scales (PinToLeft), so both eyes choose every LOD alike.
//   lod_steady=1   while pairs run, the scales never move in: the game's own value is held at the
//                  highest it wrote since pairs began (at most the flat game's 2.25, SteadyBase),
//                  so its world volumes' LOD changes no longer switch things at every distance as
//                  you walk (the default, 2026-12-16); lod_steady=0: the game's value as it comes

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo::geometry {

// --- The words -----------------------------------------------------------------------------------

struct Words {
    bool skyQuery = false;      // sky_query=1
    bool eyeFrustum = false;    // eye_frustum=1
    bool occlusionOwn = false;  // occlusion_own=1
    bool fadeKeep = false;      // fade_keep=1
    bool occlusionOff = false;  // occlusion_off=1 (B12-E)
    int lodEye = 0;             // lod_eye= (B12-F, B13): kLodEyeOff, Left, Own, Right
    float lodScale = 1.0f;      // lod_scale= (B12-F)
    bool lodScaleGiven = false; // B13-profile: lod_scale= is in the file (else stereo_profile.txt's lod)
    int lodAt = 1;              // lod_at= (far flicker): kLodAtWrite (default since 2026-12-16), kLodAtOcclusion
    bool lodSteady = true;      // lod_steady= (2026-12-16): the game's own scale held from moving in while pairs run
    // lod_only= (2026-12-16, the owner's floor holes): which of the three scales (+0x688, +0x68C,
    // +0x690: bits 1, 2, 4) take lod_scale=; the others keep the game's own. 7 = all three.
    int lodOnly = 7;
};

inline constexpr int kLodEyeOff = 0;
inline constexpr int kLodEyeLeft = 1;  // both eyes: the left eye's depth and its camera
inline constexpr int kLodEyeOwn = 2;   // each eye: its own depth (a tick back) and its camera
// B13-radius: both eyes: the last right render's depth and its camera. The one read-back both
// renders of a tick can read alike (see ChooseLod).
inline constexpr int kLodEyeRight = 3;
inline constexpr float kLodScaleMin = 0.5f;
// 8 since 2026-12-15 (was 4): the game itself only keeps each scale at least 0.05 (+0x808DA0); the
// grass's own reads clamp +0x688 to 2 (FoliageLayers.h), so above that only meshes, proxies and
// the passes' distances move out. It costs GPU time: never lower the headset rate for it.
inline constexpr float kLodScaleMax = 8.0f;

// lod_at= (far flicker, 2026-12-15): where lod_scale= is applied.
inline constexpr int kLodAtOcclusion = 0;  // at the occlusion's camera (+0x9E5ACC), as since B12-F
inline constexpr int kLodAtWrite = 1;      // where the game writes the scales (+0x808C90's end)

// lod_at=: write (game, callback, 1) or occlusion (0, off, no); anything else leaves it.
inline void LodAtValue(const std::string& value, int* mode) {
    if (value == "write" || value == "game" || value == "callback" || value == "1") *mode = kLodAtWrite;
    else if (value == "occlusion" || value == "0" || value == "off" || value == "no") *mode = kLodAtOcclusion;
}

inline const char* LodAtName(int mode) { return mode == kLodAtWrite ? "write" : "occlusion"; }

// lod_scale=: a number, clamped to [0.5, 8]; "off" or anything else not a number leaves it.
inline void ScaleValue(const std::string& value, float* scale) {
    if (value == "off" || value == "no") {
        *scale = 1.0f;
        return;
    }
    char* end = nullptr;
    const float v = std::strtof(value.c_str(), &end);
    if (value.empty() || end != value.c_str() + value.size() || !(v == v)) return;
    *scale = v < kLodScaleMin ? kLodScaleMin : v > kLodScaleMax ? kLodScaleMax : v;
}

// lod_eye=: left, own, right (or same), or off (0, no); anything else leaves it.
inline void LodEyeValue(const std::string& value, int* mode) {
    if (value == "left" || value == "1" || value == "on" || value == "yes") *mode = kLodEyeLeft;
    else if (value == "own") *mode = kLodEyeOwn;
    else if (value == "right" || value == "same") *mode = kLodEyeRight;
    else if (value == "off" || value == "0" || value == "no") *mode = kLodEyeOff;
}

// lod_only=: "all", or any of 688, 68c, 690 joined by + or , (e.g. 688+690). Unknown: left as is.
inline void LodOnlyValue(const std::string& value, int* out) {
    if (value == "all") { *out = 7; return; }
    int mask = 0;
    size_t at = 0;
    while (at <= value.size()) {
        size_t end = value.find_first_of("+,", at);
        if (end == std::string::npos) end = value.size();
        std::string part = value.substr(at, end - at);
        for (char& c : part) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (part == "688" || part == "0x688") mask |= 1;
        else if (part == "68c" || part == "0x68c") mask |= 2;
        else if (part == "690" || part == "0x690") mask |= 4;
        else if (part == "none") mask |= 0;
        else return;  // not understood: keep what was there
        at = end + 1;
    }
    *out = mask;
}

inline bool SameWords(const Words& a, const Words& b) {
    return a.skyQuery == b.skyQuery && a.eyeFrustum == b.eyeFrustum &&
           a.occlusionOwn == b.occlusionOwn && a.fadeKeep == b.fadeKeep &&
           a.occlusionOff == b.occlusionOff && a.lodEye == b.lodEye && a.lodScale == b.lodScale &&
           a.lodScaleGiven == b.lodScaleGiven && a.lodAt == b.lodAt && a.lodSteady == b.lodSteady &&
           a.lodOnly == b.lodOnly;
}

// "1", "on", "yes" turn a word on; "0", "off", "no" off; anything else leaves it as it was.
inline void WordValue(const std::string& value, bool* word) {
    if (value == "1" || value == "on" || value == "yes") *word = true;
    else if (value == "0" || value == "off" || value == "no") *word = false;
}

// The same lines native_stereo.txt's ParseSwitch reads ('#' comments, `key=value` or `key
// value`, any case); only this workstream's words are taken, the rest ignored.
inline Words ParseWords(bool there, const std::string& text) {
    Words w;
    if (!there) return w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = LowerAscii(line.substr(first));
            line.resize(line.find_last_not_of(" \t") + 1);
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                const std::string key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                const std::string value = from == std::string::npos ? "" : line.substr(from);
                if (key == "sky_query") WordValue(value, &w.skyQuery);
                else if (key == "eye_frustum") WordValue(value, &w.eyeFrustum);
                else if (key == "occlusion_own") WordValue(value, &w.occlusionOwn);
                else if (key == "fade_keep") WordValue(value, &w.fadeKeep);
                else if (key == "occlusion_off") WordValue(value, &w.occlusionOff);
                else if (key == "lod_eye") LodEyeValue(value, &w.lodEye);
                else if (key == "lod_at") LodAtValue(value, &w.lodAt);
                else if (key == "lod_steady") WordValue(value, &w.lodSteady);
                else if (key == "lod_only") LodOnlyValue(value, &w.lodOnly);
                else if (key == "lod_scale") {
                    ScaleValue(value, &w.lodScale);
                    w.lodScaleGiven = true;  // B13-profile
                }
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// --- 1. The sky's celestial query (sky_query=1) [static, build v1053.9.1110.1020] ---------------
// The occlusion query pass +0x611830 (its buffers are named "Resolved Occlusion Queries" and
// "Occl Visibility Pct" by +0x796D50) takes, for each sun and moon object (+0x7E9510 hands out
// a direction and a size), +0x796FA0(queries, context, camera r8, index, &direction, size, ...)
// twice (at +0x611A08 and +0x611A38). +0x796FA0 builds a quad from the direction alone
// (+0x9778C0 turns it into a basis; the quad's centre row is that basis's +0x30 row with w = 1,
// its three axis rows have w = 0, masked by +0x114C510), multiplies the four rows by the
// camera's relative VP (+0x430 at +0x79714A, +0x440 at +0x79706D, +0x450 at +0x79710C, +0x460 at
// +0x79713E), puts each result's z to 0 (the far plane, reverse-Z), stores the rows at [rsp+0x30],
// [rsp+0x40], [rsp+0x50] and the centre's at [rsp+0x60], and hands them on at +0x7972A6
// (`call +0x7968F0`). The camera's origin +0x550 is NOT subtracted: the quad sits one unit from
// the origin (its positional twin +0x797330 does subtract it, at +0x7973B6).
// Under the fold (B3) the right eye's +0x430 carries T(-d): a point one unit from the left eye
// is 6 cm beside the right eye, so the sun's or moon's query falls behind it or off screen and
// the right eye loses them. The fix: at +0x7972A6, in the right eye's render, the centre row
// gets back what the fold took (rows 0-2 are the same either way), so the quad is projected as
// a direction, as from the right eye. Nothing else in the camera changes.
inline constexpr uint32_t kSkyQueryPass = 0x611830;
inline constexpr uint32_t kSkyQuery = 0x796FA0;          // (queries, context, camera, index, ...)
inline constexpr uint32_t kSkyQueryCalls[] = {0x611A08, 0x611A38};
inline constexpr uint32_t kSkyQueryHand = 0x7972A6;      // call +0x7968F0 (the hook)
inline constexpr uint32_t kSkyQueryHandTarget = 0x7968F0;
inline constexpr uint32_t kSkyCentreRow = 0x60;          // [rsp + 0x60] at the hook
inline constexpr Piece kSkyQueryPieces[] = {
    {kSkyQuery, "48 8B C4 53 55 56 57 41 56 48 81 EC 50 01 00 00"},
    {0x79706D, "0F 10 AD 40 04 00 00"},           // movups xmm5, [rbp+0x440]
    {0x79710C, "0F 10 BD 50 04 00 00"},           // movups xmm7, [rbp+0x450]
    {0x79713E, "44 0F 10 85 60 04 00 00"},        // movups xmm8, [rbp+0x460]
    {0x79714A, "0F 10 A5 30 04 00 00"},           // movups xmm4, [rbp+0x430]
    {0x79726A, "45 0F C6 CE 84 44 0F 29 4C 24 60"},  // the centre's z to 0; to [rsp+0x60]
    {0x797297, "0F 29 74 24 50 0F 29 54 24 30 0F 29 5C 24 40 E8"},
    {0x79719A, "45 8B CE 4C 8B C5"},              // mov r9d, r14d; mov r8, rbp (the camera)
};

template <typename Fetch>
bool CheckSkyQuery(Fetch&& fetch) {
    for (const Piece& g : kSkyQueryPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    for (const uint32_t call : kSkyQueryCalls) {
        if (RelTarget(call, 1, 5, fetch) != kSkyQuery) return false;
    }
    return RelTarget(kSkyQueryHand, 1, 5, fetch) == kSkyQueryHandTarget;
}

// What the fold took from the relative VP's row 3: c = d0 row0 + d1 row1 + d2 row2 (FoldOffset).
// `rows` is the camera's +0x430 as stored (rows 0-2 the same folded or not).
inline void FoldTaken(const float rows[16], const float d[3], float c[4]) {
    for (int j = 0; j < 4; ++j) {
        c[j] = d[0] * rows[j] + d[1] * rows[4 + j] + d[2] * rows[8 + j];
    }
}

// The quad's centre row (w = 1 in, so it carries the fold once) given back what the fold took;
// z stays as the game left it (0, the far plane).
inline void UnfoldCentre(float row[4], const float c[4]) {
    row[0] += c[0];
    row[1] += c[1];
    row[3] += c[3];
}

// --- 6. The per-eye off-axis frustum (eye_frustum=1) -------------------------------------------
// Slot 43 hands SetViewProj VP = V * P (row vectors), P the camera's +0x200 at that moment (the
// probe's "+0x430 vs slot 43's product", B4). An eye's own projection Pe (EyeProjection: the
// eye's tangents, the game's depth rows and jitter) differs from P only in columns 0 and 1:
//   clip.x = x P00 + z P20, clip.w = z s (s = P23 = +-1), so
//   Pe's clip.x = a clip.x + b clip.w with a = Pe00 / P00, b = (Pe20 - a P20) / s (y likewise).
// So V * Pe is VP with its column 0 made a col0 + b col3 and column 1 a' col1 + b' col3: made
// from the VP alone, wherever slot 43's rotation came from. The fold (a row operation) commutes
// with it.

// VP (slot 43's product with the game's P) to the same view with the eye's Pe. False, and
// `out` left alone, when either projection is not as expected.
inline bool MixEyeColumns(const float vp[16], const float game[16], const float eye[16],
                          float out[16]) {
    if (!ProjectionAsExpected(game) || !ProjectionAsExpected(eye) || game[11] != eye[11]) {
        return false;
    }
    const float s = game[11];
    const float ax = eye[0] / game[0], ay = eye[5] / game[5];
    const float bx = (eye[8] - ax * game[8]) / s, by = (eye[9] - ay * game[9]) / s;
    float r[16];
    std::memcpy(r, vp, sizeof(r));
    for (int i = 0; i < 4; ++i) {
        r[i * 4 + 0] = ax * vp[i * 4 + 0] + bx * vp[i * 4 + 3];
        r[i * 4 + 1] = ay * vp[i * 4 + 1] + by * vp[i * 4 + 3];
    }
    std::memcpy(out, r, sizeof(r));
    return true;
}

// The tangents an eye's image is shown with (the projection layer's fov). The game drew the
// eye's [l, r] x [d, u] over its 3D region; the image may be wider than that region by
// imageTan / unionTan (cameramath::ImageTangents: bars around the 3D view), about the frustum's
// centre. `unionH`/`unionV` are the game's symmetric tangents (1/P00, 1/P11) the image's
// tanH/tanV were recorded from. False when any input is not a frustum.
inline bool ShownTangents(const float eyeTan[4], float unionH, float unionV, float imageTanH,
                          float imageTanV, float out[4]) {
    const float l = eyeTan[0], r = eyeTan[1], u = eyeTan[2], d = eyeTan[3];
    if (!(r - l > 1.0e-3f) || !(u - d > 1.0e-3f) || !(unionH > 1.0e-3f) || !(unionV > 1.0e-3f) ||
        !(imageTanH > 1.0e-3f) || !(imageTanV > 1.0e-3f)) {
        return false;
    }
    const float kh = imageTanH / unionH, kv = imageTanV / unionV;
    const float ch = 0.5f * (l + r), hh = 0.5f * (r - l);
    const float cv = 0.5f * (u + d), hv = 0.5f * (u - d);
    out[0] = ch - kh * hh;
    out[1] = ch + kh * hh;
    out[2] = cv + kv * hv;
    out[3] = cv - kv * hv;
    return true;
}

// The largest difference between VP and slot 43's product from the camera's world matrix and
// projection, relative to the matrix's size: the hook only mixes slot 43's own product.
inline float ProductError(const float vp[16], const float world[16], const float projection[16]) {
    float product[16];
    RelativeViewProj(world, projection, product);
    float scale = 1.0f;
    for (int i = 0; i < 16; ++i) scale = std::fmax(scale, std::fabs(product[i]));
    return MaxDiff(vp, product) / scale;
}
inline constexpr float kProductTolerance = 1.0e-3f;

// --- 5. CPU occlusion (occlusion_own=1) [static] ------------------------------------------------
// Frame view (+0x5A0A10) calls +0x9E5840(occlusion +0x1EAB0 of the game), then (in a 3D world)
// +0x9E5EF0, which hands the work to a job. The depth read-back is written by +0x60E984 at the
// render frame's parity index p = [+0x149F3F8] (frame end flips it, B6): its sizes at the render
// object +0x338AF90 + 0x12F24 + p * 0x34, its texture at +0x339DEB4 + p * 0x34, and the
// generation +0x33A837C is raised. The CPU cull reads the other one, 1 - p, at four places, each
// `1 - [+0x149F3F8]`: +0x9E58AE (the sizes), +0x9E596E (the mapped buffer +0x339DF50 + i * 0x20,
// kept at +0x40 and +0x110), +0x9E59E7 (0x20 bytes of the sizes to +0xF0), +0x9E6003 (the job's
// +0x339DED8 + i * 0x34). The camera cut (+0x9E5883: the cut word +0x7D8 set) writes the
// generation to +0x30, so the test at +0x9E58E5 finds no new read-back and +0x9E5EF0 hands out
// no job (+0x9E5F10 tests +0x34): on a cut the CPU cull uses no depth at all.
// With two renders a tick each render reads the other parity's, the other eye's depth. With
// pairs in the tick before (both renders ran), p in the left render is the left eye's parity of
// that tick and 1 - p the right's, so reading index p (not 1 - p) is the same eye's depth from
// one tick back. occlusion_own=1 does that at the four places, only when the last tick had a
// second render. [guess] What the job does with +0x118 (the current parity's buffer, set by
// +0x9E5C2B / +0x9E5916 when a new read-back is there) is not read: with the pin it names the
// same buffer as +0x110.
inline constexpr uint32_t kParity = kRenderFrame + 8;    // +0x149F3F8
inline constexpr uint32_t kOcclusion = 0x9E5840;
inline constexpr uint32_t kOcclusionJob = 0x9E5EF0;
// B12-E (occlusion_off=1): the hook on the cut word's test, and the cut path it jumps to.
inline constexpr uint32_t kOcclusionCutTest = 0x9E5883;   // cmp dword [r12+0x7D8], 0 (9 bytes)
inline constexpr uint32_t kOcclusionCutPath = 0x9E588E;   // mov eax, [gen]; mov [rcx+0x30], eax
inline constexpr uint32_t kOcclusionGeneration = 0x33A837C;  // raised by each depth read-back
struct ParityRead {
    uint32_t sub;      // the `sub reg, [parity]`
    uint32_t dispAt;   // its rel32
    uint32_t size;
    uint32_t hook;     // the next instruction (the hook; the register is 1 - p there)
};
inline constexpr ParityRead kParityReads[] = {
    {0x9E58AE, 2, 6, 0x9E58B4},  // eax (cdqe; imul rcx, rax, 0x34)
    {0x9E596E, 2, 6, 0x9E5974},  // eax (movsxd rsi, eax; shl rsi, 5)
    {0x9E59E7, 3, 7, 0x9E59EE},  // r15d (movsxd rax, r15d)
    {0x9E6003, 2, 6, 0x9E6009},  // edi (movsxd rax, edi; imul rcx, rax, 0x34)
};
inline constexpr Piece kOcclusionPieces[] = {
    {kOcclusion, "48 8B C4 53 41 54 48 81 EC 88 00 00 00 4C 8B 25"},
    {0x9E5883, "41 83 BC 24 D8 07 00 00 00"},              // the cut word
    {0x9E5897, "41 BF 01 00 00 00"},                       // r15d = 1
    {0x9E58A4, "41 8B C7 49 8D BD 24 2F 01 00 2B 05 ?? ?? ?? ?? 48 98 48 6B C8 34"},
    {0x9E5967, "41 8B C7 41 83 E6 FC 2B 05 ?? ?? ?? ?? 48 63 F0 48 C1 E6 05"},
    {0x9E59E7, "44 2B 3D ?? ?? ?? ?? 49 63 C7 4C 8B 7C 24 70"},
    {0x9E5F80, "BF 01 00 00 00"},                          // edi = 1
    {0x9E6003, "2B 3D ?? ?? ?? ?? 48 63 C7 48 6B C8 34"},
    {0x5A0A0D, "48 8B CD E8"},                             // frame view's call
    {0x5A0A25, "48 8B CD E8"},
    // B12-E: the cut path (occlusion_off=1): the test of the cut word, then the write of the
    // read-back's generation to the object's +0x30, which makes it see no new read-back.
    {kOcclusionCutTest, "41 83 BC 24 D8 07 00 00 00 74 09 8B 05 ?? ?? ?? ?? 89 41 30"},
};

template <typename Fetch>
bool CheckOcclusion(Fetch&& fetch) {
    for (const Piece& g : kOcclusionPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    for (const ParityRead& r : kParityReads) {
        if (RelTarget(r.sub, r.dispAt, r.size, fetch) != kParity) return false;
    }
    return RelTarget(0x5A0A10, 1, 5, fetch) == kOcclusion &&
           RelTarget(0x5A0A28, 1, 5, fetch) == kOcclusionJob &&
           RelTarget(kOcclusionCutPath, 2, 6, fetch) == kOcclusionGeneration;
}

// The read-back index wanted: 1 - p (the game's), or p (the same eye's) when pinned.
inline uint32_t PinnedIndex(uint32_t gameIndex, bool pin) {
    return pin ? (1u - gameIndex) & 1u : gameIndex;
}

// Whether a render may read its own eye's read-back: the tick before had a second render. In
// the left render (right = false) the last second render must be the tick before's; in the
// right render the one before this tick's.
inline bool OwnDepthReady(uint32_t counter, uint32_t lastRight, uint32_t rightBefore, bool right) {
    return counter != 0 && (right ? rightBefore : lastRight) == counter - 1;
}

// --- B12-E. The occlusion's camera, and occlusion_off=1 [static] -------------------------------
// +0x9E5840 also gives the occlusion object (+0x1EAB0 of the game) the camera the read-back is
// tested with: steady state (the byte +0x1819080 is 1 in the file and nothing writes it, and
// the object had a read-back the frame before) the main camera's PREVIOUS relative VP +0x380..
// +0x3BF and previous origin +0x560 (+0x9E5ACC..+0x9E5C13, scaled to the read-back's texels into
// the object's +0x60..+0xEF); only on the first new read-back after none its current +0x430 and
// +0x550 (+0x9E5C3E..). Its consumers in the render: the proxy instances' walk (+0x785742 ->
// +0xB02150: an occluded proxy set is skipped before its fade stamp, which both eyes share),
// the proxies' GPU cull (+0x7838C4 -> +0xB033B0), the grass (+0x79AEB6, its +0xB0 the read-back
// it binds), and +0x624E95, +0x6266C4, +0x62AA7F, +0x786C48, +0x79889D. So an eye's culling is
// right only when the read-back and +0x380 come from the same render: the game's own way
// (occlusion_own=0 with history_eyes=0: both the other eye's) or both this eye's tick before
// (occlusion_own=1 with history_eyes=1, if its temporal update ran first). occlusion_own=1 alone,
// or history_eyes=1 alone, tests one eye's depth with the other eye's camera, and with
// eye_frustum=1 the other eye's off-axis frustum too. occlusion_off=1 takes the cut path in
// both renders of a pair tick: +0x30 := the generation, so +0x34 is 0, +0x9E5E50 hands out no
// object (+0xB02150 then says visible), and +0x9E5EF0 no cull job (+0x9E5F10).
// Whether a render of this tick culls without the read-back: the right eye's render, or the
// left eye's when the tick before had a second render (pairs are running).
inline bool CutOcclusion(bool word, bool right, uint32_t counter, uint32_t lastRight) {
    return word && (right || (counter != 0 && lastRight == counter - 1));
}

// --- B12-F. One LOD radius for both eyes: lod_eye=, lod_scale= [static] ------------------------
// Where the distance choices come from (build v1053.9.1110.1020):
// - The camera's three LOD distance scales +0x688, +0x68C, +0x690 are written only by +0x808C90
//   (the camera's settings callback, registered by the camera's constructor at +0x801C15 and run
//   when the graphics settings change, not each frame): the setting object +0x1A07108's FOV
//   (+0x1C4) against the camera's +0x678 (clamped by 1.1 / 0.5), times the quality preset's row
//   (+0x149AF84 + 20 * [+0x1A28AC8]), times the setting's triplet ([+0x194] row: +0, +4, +8),
//   times the globals +0x33A8740, +0x33AABE0, +0x33AAC00. Not one of them reads the projection,
//   the VP or the tangents, so both eyes have the same scales.
// - Their readers: +0x809FE0 / +0x80A020 make (1/s, 1/s, 0.6/s, 0.6/s) for the distance tests
//   (the proxy walk +0x7857A8: (box - camera +0x8C0) times it, squared, against the type's
//   19.84 b^2; also +0x784B00, +0x58C8AE, +0x9DA283, +0x9E6432 the occlusion job), +0x806160
//   (+0x688, at least 0.1: the grass +0x798802, +0x799527, +0x79A080, and +0x625154, +0x627860,
//   +0x6289FD, +0x633B30), +0x806150 (+0x690: +0x612224, +0x641E89, +0x74F846). A larger scale
//   is a shorter measured distance: detail reaches farther.
// - The distance origin is the culling copy +0x8C0 (+0x130) and +0x550: the left eye's in both
//   renders under the fold (B12-E).
// - What eye_frustum=1 does change per eye: SetViewProj (+0x807010) writes the VP +0x430, its
//   inverse +0x4B0, the absolute VP +0x240 and the six planes +0x4F0 (+0x804040) and nothing
//   else; store previous copies +0x430 to +0x380. Of the selection, the one reader of those is
//   the CPU occlusion: +0x9E5840 gives the occlusion object (+0x60..+0xEF) the camera the depth
//   read-back is tested with, the previous VP +0x380 and origin +0x560 (steady path, first
//   instruction +0x9E5ACC) or the current +0x430 / +0x550 (first read-back after none,
//   +0x9E5C3E). Small, far objects (proxies, rocks, the grass's GPU test via the object's +0xF0
//   record) are the ones the low-resolution read-back can hide, and the proxy walk's fade stamps
//   are shared: one eye's verdict fades them in the other. With eye_frustum=1 the read-back is
//   one eye's off-axis image (its centre 0.27 NDC across) tested through a camera that may be
//   the other eye's: a ring at 15-30 m where the eyes disagree. With eye_frustum=0 the two
//   eyes' images are 6.4 cm apart and agree (the owner, live, 12:36).
// lod_eye=left: in both renders of a pair tick the occlusion reads the left eye's read-back (the
// four parity reads pinned so: p in the left render, 1 - p as the game's in the right) and is
// tested with the camera that drew it: at +0x9E5ACC / +0x9E5C3E r12 (the main camera, used there
// only for those reads) points at a copy whose +0x380/+0x430 hold that render's VP and
// +0x560/+0x550 its origin. Both eyes get the same verdict. lod_eye=own: each eye its own
// read-back (a tick back) with its own camera. The drawing (VP, planes) is not touched.
// B13-radius, lod_eye=right [static]: neither left nor own gives the two renders of a tick the
// SAME inputs. Under left the left render tests the left read-back of a tick back and the right
// render this tick's left one (one render of motion apart); under own each eye its own. Every
// other choice of what is drawn (ranges, LOD, proxy fades) is made from the left eye's origin
// and the camera's own scales in both renders (B12-E, B12-F), so the occlusion is the one input
// that differs, and its verdicts on small far boxes (rocks, proxies, grass at 15-30 m, a few
// texels of the low-resolution read-back, the ground nearly level with their bottoms) are
// marginal: two independent verdicts flip apart, and an object is drawn in one eye only.
// The last right render's read-back (index 1 - p in the left render, the game's own read, and
// p in the right render) is the one both renders can read: the left render of a tick writes
// the other index, and the right render writes its own only after its cull has read it (the
// CPU reads are done by step 46, before its frame end submits). So both renders take that
// read-back and the right camera that drew it: the same depth, the same camera, the same boxes
// from the same origin, hence the same verdict, object for object, in both eyes.
inline constexpr uint32_t kLodSteady = 0x9E5ACC;   // movups xmm2, [r12+0x3B0] (the hook)
inline constexpr uint32_t kLodCurrent = 0x9E5C3E;  // movups xmm2, [r12+0x460] (the hook)
inline constexpr uint32_t kLodScales = 0x808C90;   // the camera's LOD scales from the settings
inline constexpr uint32_t kLodScaleAt[3] = {0x688, 0x68C, 0x690};
inline constexpr Piece kLodPieces[] = {
    {0x9E5AC6, "0F 84 72 01 00 00 41 0F 10 94 24 B0 03 00 00"},  // je current; [r12+0x3B0]
    {0x9E5B7A, "41 0F 10 94 24 80 03 00 00"},                    // [r12+0x380]
    {0x9E5BCA, "41 0F 10 84 24 60 05 00 00 0F 11 83 A0 00 00 00 41 0F 10 84 24 80 03 00 00"},
    {0x9E5C13, "E9 6D 01 00 00"},                                // jmp to the shared tail
    {kLodCurrent, "41 0F 10 94 24 60 04 00 00"},
    {0x9E5D3C, "41 0F 10 84 24 50 05 00 00 0F 11 83 A0 00 00 00 41 0F 10 84 24 30 04 00 00"},
    {0x9E5D85, "0F 11 8B E0 00 00 00 0F 28 7C 24 50"},
    {0x9E5DAF, "41 5C 5B C3"},                                   // pop r12: r12 used no more
    {kLodScales, "40 53 48 83 EC 40 48 8B D9 0F 29 74 24 30 48 8D"},
    {0x808D47, "F3 0F 11 83 88 06 00 00"},
    {0x808D73, "F3 0F 11 83 8C 06 00 00"},
    {0x808D96, "F3 0F 11 83 90 06 00 00"},
    {0x809FE0, "F3 0F 10 1D ?? ?? ?? ?? 48 8B 81 E8 06 00 00 F3 0F 5E 98 88 06 00 00"},
};

template <typename Fetch>
bool CheckLod(Fetch&& fetch) {
    for (const Piece& g : kLodPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    // The camera's constructor hands +0x808C90 out (lea rax, [rip+...]) and +0x9E5AC6's je goes
    // to the current path.
    return RelTarget(0x801C15, 3, 7, fetch) == kLodScales &&
           RelTarget(0x9E5AC6, 2, 6, fetch) == kLodCurrent;
}

// A render's camera for the occlusion, kept by our hook: the eye that drew it, its tick and the
// read-back parity it wrote.
struct LodCamera {
    bool valid = false;
    bool right = false;
    uint32_t counter = 0;
    uint32_t parity = 0;
    float vp[16] = {};
    float origin[4] = {};
};

// What a render of a pair tick takes (computed once, at its first parity read).
struct LodChoice {
    bool active = false;  // lod_eye= is on and this is a pair tick's render
    bool have = false;    // the source eye's camera is there
    int source = 0;       // the eye whose read-back and camera are taken (0 left, 1 right)
    bool pin = false;     // read p (not the game's 1 - p)
};

// mode: lod_eye; right: the render is the right eye's; counter: the frame counter; lastRight:
// the counter of the last second render (this tick's in the right render); p: this render's
// parity; cams: each eye's last camera.
inline LodChoice ChooseLod(int mode, bool right, uint32_t counter, uint32_t lastRight, uint32_t p,
                           const LodCamera cams[2]) {
    LodChoice c;
    if (mode == kLodEyeOff || counter == 0) return c;
    if (!right && lastRight != counter - 1) return c;  // the left render, pairs not running
    c.active = true;
    c.source = mode == kLodEyeLeft ? 0 : mode == kLodEyeRight ? 1 : (right ? 1 : 0);
    // The source eye's latest render: this tick's left in the right render, else a tick back
    // (lod_eye=right: the right render of the tick before, in both renders).
    const uint32_t want = (c.source == 0 && right) ? counter : counter - 1;
    const LodCamera& s = cams[c.source];
    if (!s.valid || s.right != (c.source == 1) || s.counter != want || s.parity > 1) return c;
    c.have = true;
    c.pin = s.parity == (p & 1u);
    return c;
}

// lod_steady= (2026-12-16; the owner: pop-in at ~10 m, ~50 m, ~100 m and 500-1000 m, buildings and
// their soft shadows). The log of 08:37-08:40 (FG per eye, lod 4): `B12-F 10 s: ... +0x688 1.055 ->
// 4.219` at 08:38:03, `1.572 -> 6.289` ten seconds later, then 1.582; 08:28-08:30 the same: 1.055,
// 1.115, 1.079, 1.580, 1.566 (and the foliage probe's "LOD scales" 4.22, 4.27, 4.30, 5.60, 6.32,
// 6.16, 5.42 in between: a blend, not a step). The game's own scale is its FOV term (0.469 in the
// headset) times the world volumes' LOD_ADJUST (2.25 out in the open, 3.37 in some places), blended
// as Jin walks between volumes. Every LOD distance follows it, so while it blends down every
// distance band moves in at once: things switch to their lower detail (or out) at 10 m and at
// 1000 m alike, a third nearer. That is the game's own behaviour (flat play does it too, at 1/0.469
// times the distances, where a switch is fewer pixels); our lod_scale= only multiplies it. Held:
// while pairs run, the base is the highest the game wrote since they began (never above the flat
// game's 2.25: the cost stays bounded), so the distances only ever move out; a pause, a menu or a
// cutscene (not pairs) start it over.
inline constexpr float kSteadyMost = 2.25f;
struct SteadyBase {
    bool have = false;
    float most = 0.0f;
};

inline float Steady(SteadyBase* s, float base, bool pairs, bool on) {
    if (!on || !pairs || !(base > 0.0f) || !std::isfinite(base)) {
        s->have = false;
        return base;
    }
    if (!s->have || base > s->most) {
        s->most = base;
        s->have = true;
    }
    const float cap = base > kSteadyMost ? base : kSteadyMost;
    return s->most < cap ? s->most : cap;
}

// lod_scale=: the value a scale field gets, tracking what the game wrote. `base` is the game's
// value, `written` ours; a value that is neither means the game wrote it again (its settings
// callback): that is the new base.
struct ScaleTrack {
    bool have = false;
    float base = 0.0f;
    float written = 0.0f;
};

// `steady` (lod_steady=): the base to scale, when given; the game's own otherwise.
inline float NextScale(ScaleTrack* t, float now, float scale, SteadyBase* steady = nullptr, bool pairs = false) {
    if (!t->have || now != t->written) {
        t->base = now;
        t->have = true;
    }
    t->written = (steady ? Steady(steady, t->base, pairs, true) : t->base) * scale;
    return t->written;
}

// --- Far flicker (2026-12-15): where the scale is applied, and what the readers see -----------
// The log (2026-12-15 12:42-12:50, lod 4): `B12-F 10 s: ... 2058 writes` in 343 pairs, 6 a pair:
// all three scales were found as the game's own value again in EVERY render, so +0x808C90 (the
// only writer, B12-F) runs each render, not only when the settings change (FoliageLayers.h: its
// LOD_ADJUST input is blended by the world volumes as Jin moves). Our scale was written only at
// the occlusion's camera, so a reader before that point in a render sees the game's own scale
// (1.055 in the headset), one after it ours (4.22): two LOD distances in one render, a quarter
// apart. lod_at=write applies the scale at the callback's end instead (one exit, +0x808DCC:
// movaps xmm6, [rsp+0x30]; rbx the camera), so every reader sees the same value.
inline constexpr uint32_t kLodScalesEnd = 0x808DCC;  // the hook: after the stores and their clamps
inline constexpr uint32_t kLodRangeRead = 0x809FEF;  // divss xmm3, [rax+0x688] (rax the camera)
inline constexpr uint32_t kLodRangeRead2 = 0x80A02F; // divss xmm3, [rax+0x68C]
inline constexpr Piece kFarPieces[] = {
    {kLodScalesEnd, "0F 28 74 24 30 0F 28 7C 24 20 48 83 C4 40 5B C3"},
    {0x809FE0, "F3 0F 10 1D ?? ?? ?? ?? 48 8B 81 E8 06 00 00 F3 0F 5E 98 88 06 00 00"},
    {0x80A020, "F3 0F 10 1D ?? ?? ?? ?? 48 8B 81 E8 06 00 00 F3 0F 5E 98 8C 06 00 00"},
};

template <typename Fetch>
bool CheckFarLod(Fetch&& fetch) {
    for (const Piece& g : kFarPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    return true;
}

// Both eyes' LOD alike (fix/fg-pingpong-all, 2026-12-16; the owner: "pop-in of far (~100 m)
// buildings and their soft shadows, and pop-in at medium (~50 m)"). The game writes its scale again
// in every render from inputs that follow the camera (its world volumes' LOD_ADJUST, the FOV term),
// so the left and the right render of one tick could each get their own value: at a LOD boundary
// one eye would switch a tick before the other, and each eye's frame generation would interpolate
// across it. The right render of a pair tick gets the scales the left render of the same tick got.
struct PairScales {
    uint32_t counter = 0;  // the tick of the left render that wrote them
    bool have[3] = {false, false, false};
    float value[3] = {};
};

// `want` for scale k in this render: the left render's of the same tick in the right render (and
// *differed when the right render's own differed), else `want` (kept for the right one).
inline float PinToLeft(PairScales* p, int k, bool right, uint32_t counter, float want, bool* pinned,
                       bool* differed) {
    *pinned = *differed = false;
    if (k < 0 || k > 2) return want;
    if (!right) {
        if (p->counter != counter) {
            p->have[0] = p->have[1] = p->have[2] = false;
            p->counter = counter;
        }
        p->have[k] = true;
        p->value[k] = want;
        return want;
    }
    if (!p->have[k] || p->counter != counter) return want;
    *pinned = true;
    *differed = p->value[k] != want;
    return p->value[k];
}

// lod_at=write: at the callback's end, the game's new value `raw` becomes the base and ours is
// written; the occlusion's NextScale then finds it as written and leaves it.
inline float AtWrite(ScaleTrack* t, float raw, float scale, SteadyBase* steady = nullptr, bool pairs = false) {
    t->base = raw;
    t->have = true;
    t->written = (steady ? Steady(steady, raw, pairs, true) : raw) * scale;
    return t->written;
}

// What a reader of a scale saw, against the game's value and ours (the 10 s probe).
enum class ScaleSeen { Ours, Game, Other };
inline ScaleSeen Seen(float v, float base, float ours) {
    if (v == ours) return ScaleSeen::Ours;  // also the game's when the scale is 1
    if (v == base) return ScaleSeen::Game;
    return ScaleSeen::Other;
}

// --- 4. Object fades (fade_keep=1) [static] -------------------------------------------------------
// +0x785320 (called at +0x784088; rbp = [rdx], the view, whose camera is [rbp+0x6E8]) walks the
// proxy instances. It keeps one frame stamp per instance, [rsi+0x78][i]: the frame counter
// +0x1A06750 when the instance is in range (+0x785A22), and, when not but the camera's cut byte
// +0x7DC (read at +0x785793, kept at [rsp+0x23] at +0x7857A1) is set, counter - n - 1 (+0x785A34;
// n = (0x7D + [+0x34B78B0]) / [+0x34B78B0]). It fades while counter - stamp <= n (+0x785A51).
// The stamp is the counter itself, which the second render does not advance, so it is not
// advanced twice in a pair tick [static: ruled out]. What does snap it is a cut in the second
// render: our history_cut= (B11) writes the cut byte before the right eye, and every instance out
// of range then gets counter - n - 1, its fade ended at once. fade_keep=1 hides only our own cut
// from +0x785320 (cl = 0 at +0x7857A1, on the main camera); the game's own cuts stay.
inline constexpr uint32_t kFadeWalk = 0x785320;
inline constexpr uint32_t kFadeCutKeep = 0x7857A1;  // mov [rsp+0x23], cl (the hook)
inline constexpr uint32_t kFadeCamera = 0x6E8;      // [rbp+0x6E8], rax at the hook
inline constexpr Piece kFadePieces[] = {
    {kFadeWalk, "4C 8B DC 56 57 48 81 EC A8 01 00 00"},
    {0x785784, "48 8B 85 E8 06 00 00"},          // mov rax, [rbp+0x6E8]
    {0x785793, "0F B6 88 DC 07 00 00"},          // movzx ecx, byte [rax+0x7DC]
    {0x78579A, "0F 10 B0 C0 08 00 00"},
    {kFadeCutKeep, "88 4C 24 23 48 8B CD E8"},
    {0x785A1E, "48 8B 56 78 8B 0D"},             // the stamp: counter when in range
    {0x785A2E, "38 4C 24 23 74 13"},             // ... else on a cut
    {0x785A34, "8B 0D ?? ?? ?? ?? 48 8B 46 78 41 2B C8 FF C9 42 89 0C B8"},
    {0x785A4B, "8B 0D ?? ?? ?? ?? 42 2B 0C B8"},
};

template <typename Fetch>
bool CheckFades(Fetch&& fetch) {
    for (const Piece& g : kFadePieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    return RelTarget(0x785A22, 2, 6, fetch) == kFrameCounter &&
           RelTarget(0x785A34, 2, 6, fetch) == kFrameCounter &&
           RelTarget(0x785A4B, 2, 6, fetch) == kFrameCounter &&
           RelTarget(0x784088, 1, 5, fetch) == kFadeWalk;
}

// B13 shadow fade (2026-12-14, fade_keep=1 too) [static]: the shadow filter +0x643350 writes the
// sun shadows' distance fade into its constants (+0x220 the scale, +0x224 the offset, from the
// last cascade's range), and then, when the main camera's cut byte +0x7DC is set (+0x6439B1),
// zeroes both (+0x6439C9): for that render the shadows' distance fade is gone. With
// history_cut=right every right render saw such a cut, so the right eye's far shadows popped as
// the head turned (the owner, 10:38: "a small pop-in for shadows when I move my head left and
// right"). fade_keep=1 skips the zeroing for our own cuts only (to +0x6439BA, the debug byte's
// test that follows); the game's own cuts stay.
inline constexpr uint32_t kShadowFadeCut = 0x6439B1;   // cmp byte [rbx+0x7DC], 0 (the hook)
inline constexpr uint32_t kShadowFadeKeep = 0x6439BA;  // cmp byte [debug], 0: the uncut path
inline constexpr uint8_t kShadowFadeBytes[] = {
    0xF3, 0x41, 0x0F, 0x11, 0xB7, 0x24, 0x02, 0x00, 0x00,  // +0x6439A8 movss [r15+0x224], xmm6
    0x80, 0xBB, 0xDC, 0x07, 0x00, 0x00, 0x00,              // +0x6439B1 cmp byte [rbx+0x7DC], 0
    0x75, 0x0D,                                            // jne +0x6439C7
    0x80, 0x3D,                                            // +0x6439BA cmp byte [rip+..], 0
};
inline constexpr uint32_t kShadowFadeBytesAt = 0x6439A8;
inline constexpr uint8_t kShadowFadeZero[] = {0x33, 0xC0, 0x49, 0x89, 0x87, 0x20, 0x02, 0x00, 0x00};
inline constexpr uint32_t kShadowFadeZeroAt = 0x6439C7;  // xor eax, eax; mov [r15+0x220], rax

// Whether the cut a render sees is ours (history_cut=), by the render: bit 0 the left eye's,
// bit 1 the right's.
inline bool OwnCut(uint8_t bits, bool right) {
    return (bits & (right ? 2u : 1u)) != 0;
}

// --- 2. Fog rays and 3. particle light planes: not found (docs/NATIVE-STEREO.md B12-B) ---------

}  // namespace tsv::syncstereo::geometry
