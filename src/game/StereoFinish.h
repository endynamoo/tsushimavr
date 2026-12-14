#pragma once

// Native stereo, the last open items (docs/NATIVE-STEREO.md B12-D): the volumetric fog's history
// and rays, the proxy instances' CPU-written upload buffers, and the GPU particles' camera. Pure
// helpers and the places, tested in tests/stereo_finish_selftest.cpp; the hooks are in
// StereoFinishGame.cpp. Every word is off by default, and nothing here runs without
// native_stereo.txt `on` (the AER path never reaches it).
//
// Words (native_stereo.txt, each on its own line, as B11's):
//   fog_history=1   each eye its own volumetric fog history (two of the game's 3D textures each)
//   fog_rays=1      the right eye's fog built from its own position, not the left eye's
//   own_proxy=1     the right render its own four proxy upload buffers (RPS arrays, group bits,
//                   cull counts), so it does not rewrite the left eye's before the GPU read them
//   particle_eye=1  with particles=1: the GPU particles' camera in the right render is the right
//                   eye's position (billboards, sorting and the particles' camera planes)
//   fog_composite=1 with fog_history=1: the right render's fog composite reads the sun's shadow
//                   accumulation its own fog pass just wrote, not the left eye's of the tick
//                   before (fix/ns-canopy-light)

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo::finish {

// --- The words -----------------------------------------------------------------------------------

struct Words {
    bool fogHistory = false;   // fog_history=1
    bool fogRays = false;      // fog_rays=1
    bool ownProxy = false;     // own_proxy=1
    bool particleEye = false;  // particle_eye=1
    bool fogComposite = false; // fog_composite=1 (fix/ns-canopy-light)
};

inline int WordBits(const Words& w) {
    int bits = w.fogHistory ? 1 : 0;
    if (w.fogRays) bits |= 2;
    if (w.ownProxy) bits |= 4;
    if (w.particleEye) bits |= 8;
    if (w.fogComposite) bits |= 16;
    return bits;
}

inline bool SameWords(const Words& a, const Words& b) {
    return WordBits(a) == WordBits(b);
}

// "1", "on", "yes" turn a word on; "0", "off", "no" off; anything else leaves it as it was.
inline void WordValue(const std::string& value, bool* word) {
    if (value == "1" || value == "on" || value == "yes") *word = true;
    else if (value == "0" || value == "off" || value == "no") *word = false;
}

// The same lines native_stereo.txt's ParseSwitch reads ('#' comments, `key=value` or `key
// value`, any case); only these words are taken, the rest ignored.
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
                if (key == "fog_history") WordValue(value, &w.fogHistory);
                else if (key == "fog_rays") WordValue(value, &w.fogRays);
                else if (key == "own_proxy") WordValue(value, &w.ownProxy);
                else if (key == "particle_eye") WordValue(value, &w.particleEye);
                else if (key == "fog_composite") WordValue(value, &w.fogComposite);
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// --- 1. The volumetric fog [static, build v1053.9.1110.1020] --------------------------------------
// The fog's six 3D textures are made by +0x607730(AA object +0x338AF90), once from the
// renderer's set-up (+0x61820F) and again from the AA object's reset (+0x617988, when its byte
// +0x1D411 is set: a quality change): VolFog::Final +0xF030, ::Light +0xF050, ::ShadowAccum0/1
// +0xF070/+0xF090, ::LocalAccum0/1 +0xF0B0/+0xF0D0 (0x20-byte texture objects; +0x04 bit 31
// "made", +0x10 the pool handle), each by +0x568E10 with the settings' fog size. The rest of the
// code names them only in the fog pass and in the composite (Final, Light: +0x741D3B, +0x9AE999,
// +0x9AFEF1).
// The fog pass is +0x63C230(camera rcx, context, async context, ...), called twice from
// +0x60DB.. (+0x60DD48 async, +0x60DD75 graphics) with rcx = [+0x1EF09D0], the main camera. It:
// - takes p = [+0x149F3FC] (the render frame's +0xC parity word; frame end flips it at every
//   call, B12-A) and binds ShadowAccum[p] and LocalAccum[p] as the history it reads
//   (+0x63C313..+0x63C357, descriptors at +0x63C3BA/+0x63C3DC) and ShadowAccum[1 - p],
//   LocalAccum[1 - p] as the ones it writes (+0x63C30B, +0x63C31C; +0x63C3FE/+0x63C41A), with
//   Final and Light (+0x63C422/+0x63C442);
// - uses the history only when the stamp +0x14AD820 is the frame counter - 1 and the camera's
//   cut word +0x7D8 is 0 (+0x63D33E..+0x63D356, else the history's weight [cb+0x380] is 0), and
//   then writes the stamp := counter (+0x63D377). B5 rewinds this stamp before the second
//   render (it is its "lighting" stamp), so the right eye takes history too.
// With two renders a tick the parity word flips between them, so each eye reads what the other
// wrote: the left eye ShadowAccum[P] (the right's, one tick old), the right eye ShadowAccum[1-P]
// (the left's of this tick). That is the shared fog history (B6). With history_cut= (B11) as
// the only cover.
// - It builds its rays from the camera's inverse relative VP +0x4B0..+0x4EF (loaded into xmm11,
//   xmm9, xmm12, xmm13 at +0x63C4D5..+0x63C4ED) times fixed UV-to-NDC matrices, keeping only xyz
//   of three rows (no divide by w: +0x63C78D..+0x63C7F7 to [cb+0x19C..+0x1BF]); the camera's
//   reprojection +0x2C0 (clip to the previous clip, from the temporal update +0x809D0C); and the
//   origin +0x550 to [cb+0x360] (+0x63CA81) and to the sun's shadow set-up (+0x63CE21 ->
//   +0x64D250; +0x64F260 subtracts the cascades' origin from the camera's +0x550 itself).
// Under the fold (B3) the right eye's +0x4B0 is inv(T(-d) VP) = inv(VP) T(d): positions come
// out relative to the LEFT eye's origin, and with no divide by w the rays' xyz carry d once per
// unit of w, so the fog's rays start at the left eye and lean by d over depth: bent fog in the
// right eye [spec, the symptom; our reading of the math].
// fog_rays=1 gives the pass, in the right eye's render only, the right eye as an unfolded
// camera: each inverse row's xyz minus d * its w (inv(VP) itself), and the origin + d (the
// shadow set-up's and +0x64F260's too, so what the pass makes relative to the origin is all
// relative to the same eye). The camera in memory is not written (other passes may read it at
// the same time on other threads).
inline constexpr uint32_t kAaObject = 0x338AF90;
inline constexpr uint32_t kFogMake = 0x607730;
inline constexpr uint32_t kFogMakeCall = 0x61820F;      // the renderer's set-up
inline constexpr uint32_t kFogMakeAgain = 0x617988;     // the AA reset (quality change)
inline constexpr uint32_t kFogTextures = 0xF030;        // AA + this: Final, Light, SA0, SA1, LA0, LA1
inline constexpr uint32_t kFogHistory = 0xF070;         // AA + this: SA0, SA1, LA0, LA1
inline constexpr int kFogTextureCount = 6;
inline constexpr size_t kTextureObject = 0x20;
inline constexpr uint32_t kTextureRelease = 0x7E1140;  // (texture object): its pool handle freed
inline constexpr uint32_t kFogPass = 0x63C230;
inline constexpr uint32_t kFogCalls[] = {0x60DD48, 0x60DD75};
inline constexpr uint32_t kFogParity = kRenderFrame + 0xC;  // +0x149F3FC
inline constexpr uint32_t kFogStamp = 0x14AD820;
inline constexpr uint32_t kFogEnter = 0x63C2A3;  // cmp byte [+0x1CD5D29], 0 (the hook; rcx camera)
inline constexpr uint32_t kFogRows = 0x63C4F5;   // after the inverse VP's four rows (the hook)
inline constexpr uint32_t kFogOrigin = 0x63CA89;   // after movups xmm8, [rbx+0x550] (the hook)
inline constexpr uint32_t kFogSunOrigin = 0x63CE28;  // after movups xmm1, [rbx+0x550] (the hook)
inline constexpr uint32_t kFogLeave = 0x63D54B;  // the one way out (the hook)
inline constexpr uint32_t kCascadeOrigin = 0x64F27A;  // +0x64F260 after movups xmm2, [r8+0x550]
inline constexpr Piece kFogPieces[] = {
    // The making: six objects from +0xF030 on, each made unless already there.
    {kFogMake, "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 41 54 41 55 41 56 41 57 48 83 EC "
               "60 4C 8D B1 30 F0 00 00 48 8B D9 49 8B CE E8"},
    {0x60776A, "48 8D AB 50 F0 00 00"},
    {0x607785, "4C 8D BB 70 F0 00 00"},
    {0x6077A0, "4C 8D A3 90 F0 00 00"},
    {0x6077BB, "48 8D BB B0 F0 00 00"},
    {0x6077DE, "4C 8D AB D0 F0 00 00"},
    {kFogMakeCall - 3, "48 8B CE E8"},
    {kFogMakeAgain - 10, "48 8B CB 40 88 AB 11 D4 01 00 E8"},  // its byte +0x1D411 cleared
    {0x607762, "49 8B CE E8"},  // a made one released first: +0x7E1140
    {kTextureRelease, "8B 41 10 89 44 24 08 8B 41 14 48 8D 0D ?? ?? ?? ?? 89 44 24 0C"},
    // The pass: the parity, the read and written slots.
    {kFogPass, "48 8B C4 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 78 FD FF FF"},
    {kFogEnter, "80 3D ?? ?? ?? ?? 00 4C 8D 2D ?? ?? ?? ?? 8B 85 B0 02 00 00 49 8D BD 70 F0 00 00"},
    {0x63C2C9, "4D 8D B5 B0 F0 00 00 48 8B D9 48 89 4C 24 68"},
    {0x63C2DF, "48 63 15 ?? ?? ?? ?? 41 BF 01 00 00 00"},
    {0x63C2F8, "41 8B C7 49 C1 E0 05 2B C2 48 63 C8 45 33 E4 48 C1 E1 05 48 03 F9"},
    {0x63C313, "43 0F 10 84 28 70 F0 00 00 4C 03 F1"},
    // The rays: the inverse VP's rows, the origin twice.
    {0x63C4D5, "44 0F 10 9B B0 04 00 00 44 0F 10 8B C0 04 00 00 44 0F 10 A3 D0 04 00 00 44 0F 10 "
               "AB E0 04 00 00 41 0F 59 E8 0F 29 8D C0 00 00 00"},
    {0x63CA81, "44 0F 10 83 50 05 00 00 0F 57 DB"},
    {0x63CE21, "0F 10 8B 50 05 00 00 4C 8D 8D 10 01 00 00"},
    // The history's stamp and the cut word.
    {0x63D336, "8B 05 ?? ?? ?? ?? FF C8 39 05 ?? ?? ?? ?? 75 12 83 BF D8 07 00 00 00"},
    {kFogLeave, "48 8B 8D 90 01 00 00 48 33 CC E8"},
    // The cascades' origin, read from the camera passed in r8.
    {0x64F260, "48 83 EC 78 48 8B 81 E0 00 00 00 0F 28 0D ?? ?? ?? ?? 41 0F 10 90 50 05 00 00 0F 28 "
               "C1 0F 29 74 24 60 0F 5C 90 50 05 00 00"},
    // Its callers pass the main camera.
    {0x60DC3D, "48 8B 1D"},
    {0x60DD41, "48 8B CB 89 44 24 20 E8"},
    {0x60DD72, "48 8B CB E8"},
};

template <typename Fetch>
bool CheckFog(Fetch&& fetch) {
    for (const Piece& g : kFogPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    for (const uint32_t call : kFogCalls) {
        if (RelTarget(call, 1, 5, fetch) != kFogPass) return false;
    }
    return RelTarget(kFogMakeCall, 1, 5, fetch) == kFogMake &&
           RelTarget(kFogMakeAgain, 1, 5, fetch) == kFogMake &&
           RelTarget(0x607765, 1, 5, fetch) == kTextureRelease &&
           RelTarget(0x63C2AA, 3, 7, fetch) == kAaObject &&
           RelTarget(0x63C2DF, 3, 7, fetch) == kFogParity &&
           RelTarget(0x63D336, 2, 6, fetch) == kFrameCounter &&
           RelTarget(0x63D33E, 2, 6, fetch) == kFogStamp &&
           RelTarget(0x63D377, 3, 7, fetch) == kFogStamp &&
           RelTarget(0x60DC3D, 3, 7, fetch) == kMainCamera;
}

// Each eye's two history textures play ping-pong: the pass reads slot p and writes slot 1 - p.
// With two renders a tick each eye always gets the same p (P for the left, 1 - P for the right),
// so on its own it would read the slot it did not write. Before an eye's pass, its pair is laid
// out so that slot p holds what that eye wrote last: swapped when it read slot p last time too.
// lastP < 0: not known (the first pass, or the game made its textures again): as it is.
inline bool FogSwapWanted(int lastP, int p) {
    return lastP >= 0 && (p & 1) == lastP;
}

// The unfolded camera for the right eye (fog_rays=1): the fold made the relative VP
// VP' = T(-d) VP (row 3 minus d . rows 0-2), so the inverse the camera keeps is
// inv(VP') = inv(VP) T(d). inv(VP) = inv(VP') T(-d): each row's xyz minus d times its w.
inline void UnfoldInverseRow(float row[4], const float d[3]) {
    row[0] -= d[0] * row[3];
    row[1] -= d[1] * row[3];
    row[2] -= d[2] * row[3];
}

// The origin the right eye is drawn from: the left eye's plus d (w kept).
inline void EyeOrigin(float origin[4], const float d[3]) {
    origin[0] += d[0];
    origin[1] += d[1];
    origin[2] += d[2];
}

// --- 2. The proxy instances' upload buffers (own_proxy=1) [static] --------------------------------
// The object +0x34B78D0 (B12-A's "other per-parity object") draws the proxy instances (the fade
// walk +0x785320 is its job's). What it keeps per parity of the frame counter (+0x3120: two
// 0xF0000-byte arrays of each instance type's offsets, `counter & 1`, +0x7843FC/+0x787496;
// +0x30D0: two 0x104000-byte record arrays) is written and read only by its own CPU jobs and
// its worker thread (+0x7873B0), and the second render starts only after the first render's
// step 46 (+0x4DBAA0) waited for every job and then for the object's own handles (its tail call
// +0x788340 on +0x34B78D0 at +0x4DBB6B): both renders use the same half, one after the other,
// with no reader left: safe. Its 12 grown buffers (+0x3180, allocator flags 0x20002) are
// written by its compute job (+0x783220, bound as UAVs by +0x5072E0) and read by the GPU only,
// in queue order: safe.
// What is NOT safe: four CPU-written upload buffers, single (no parity), persistently mapped
// (+0x7E3020 returns [obj+8]+0x30) and rewritten from offset 0 by every render:
//   +0x30E0 "RPS Array" (0x5000 x 0x22C bytes), +0x3100 "RPS Range Array" (0x5000 x 8), both
//     mapped and filled by the prepare +0x783850 (+0x7838FE, +0x78391C);
//   +0x3158 "GroupFLarge" (0x40000 x 4), filled by the walk from its cursor +0x3178, which the
//     prepare zeroes (+0x78390C; +0x785019);
//   +0x3338 "Proxyset Cull Inst Count" (0x5000 x 4), filled by the worker (+0x7873F5).
// The right render rewrites them while the GPU may not yet have drawn the left eye's proxies
// (the race B12-A found for the AA streams). own_proxy=1 gives the right render its own four,
// made with the game's constructor +0x7E2340 and allocator +0x7E2A20 with the init's own
// arguments (+0x7880C1.., +0x78813C.., +0x7881DC..), swapped in by content for the second
// render (all of its jobs are done when it returns, its own step 46) and back right after.
inline constexpr uint32_t kProxyObject = 0x34B78D0;
struct ProxyBuffer {
    uint32_t offset;   // in the object
    int stride;        // the allocator's edx
    int count;         // r8d
    int r9;            // r9d
    int flags;         // [rsp+0x20]
    int tag;           // [rsp+0x28]
    const char* name;  // the game's own name for it
};
inline constexpr ProxyBuffer kProxyBuffers[] = {
    {0x30E0, 0x22C, 0x5000, 0x10, 4, 0x2D, "RPS Array"},
    {0x3100, 8, 0x5000, 0x10, 4, 0x2D, "RPS Range Array"},
    {0x3158, 4, 0x40000, 0x10, 4, 0x2D, "GroupFLarge"},
    {0x3338, 4, 0x5000, 4, 1, 0x2D, "Proxyset Cull Inst Count"},
};
inline constexpr int kProxyBufferCount = static_cast<int>(std::size(kProxyBuffers));
inline constexpr uint32_t kBufferCtor = 0x7E2340;
inline constexpr uint32_t kBufferAlloc = 0x7E2A20;
inline constexpr uint32_t kBufferMap = 0x7E3020;
inline constexpr Piece kProxyPieces[] = {
    // The init's allocations, with the arguments above.
    {0x7880C1, "BA 2C 02 00 00 C7 44 24 28 2D 00 00 00 44 8D 4D 10 C7 44 24 20 04 00 00 00 41 B8 "
               "00 50 00 00 48 8D 8E E0 30 00 00 E8"},
    {0x7880EC, "8D 55 08 C7 44 24 28 2D 00 00 00 44 8D 4D 10 C7 44 24 20 04 00 00 00 41 B8 00 50 "
               "00 00 48 8D 8E 00 31 00 00 E8"},
    {0x78813C, "BA 04 00 00 00 C7 44 24 28 2D 00 00 00 44 8B CA C7 44 24 20 01 00 00 00 41 B8 00 "
               "50 00 00 48 8D 8E 38 33 00 00 E8"},
    {0x7881DC, "8D 57 04 C7 44 24 28 2D 00 00 00 44 8D 4F 10 C7 44 24 20 04 00 00 00 41 B8 00 00 "
               "04 00 48 8D 8E 58 31 00 00 E8"},
    // The writers: the prepare's maps and the cursor reset, the walk's, the worker's.
    {0x7838FE, "49 8D 8E E0 30 00 00 41 89 B6 50 31 00 00 41 89 B6 78 31 00 00 89 74 24 34 E8"},
    {0x78391C, "49 8D 8E 00 31 00 00 4C 8B E8 E8"},
    {0x785019, "48 8D 8D 58 31 00 00 89 BE B8 01 00 00 49 8B 5D 20 E8"},
    {0x7873F5, "48 8D 8B 38 33 00 00 48 C1 E7 02 E8"},
    // The persistent map.
    {kBufferMap, "48 8B 41 08 48 8B 40 30 C3"},
    // Step 46 waits for the object's own handles last.
    {0x4DBB6B, "48 8D 0D ?? ?? ?? ?? 48 8B 5C 24 38 48 83 C4 20 5F E9"},
};

template <typename Fetch>
bool CheckProxy(Fetch&& fetch) {
    for (const Piece& g : kProxyPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    return RelTarget(0x7880E7, 1, 5, fetch) == kBufferAlloc &&
           RelTarget(0x788110, 1, 5, fetch) == kBufferAlloc &&
           RelTarget(0x788161, 1, 5, fetch) == kBufferAlloc &&
           RelTarget(0x788200, 1, 5, fetch) == kBufferAlloc &&
           RelTarget(0x783917, 1, 5, fetch) == kBufferMap &&
           RelTarget(0x783926, 1, 5, fetch) == kBufferMap &&
           RelTarget(0x78502A, 1, 5, fetch) == kBufferMap &&
           RelTarget(0x787400, 1, 5, fetch) == kBufferMap &&
           RelTarget(0x4DBB6B, 3, 7, fetch) == kProxyObject &&
           RelTarget(0x4DBB7C, 1, 5, fetch) == 0x788340;
}


// --- 3. The GPU particles' camera (particle_eye=1) [static] --------------------------------------
// The particle step +0x74E5F0 (B5: left out of the second render unless particles=1) calls
// +0x74F2F0(particle system) at +0x74E751, which reads the camera [+0x1EF09D8] (r14): its
// culling copy of the world matrix +0x850..+0x88F (rows forward, left, up, position: the
// position into xmm10 at +0x74F366, -position into xmm7 at +0x74F376 for the planes), its cut
// byte, FOV +0x670, near +0x664 and origin +0x550 (+0x74F666), and writes them, with planes it
// derives from them (the rcpps blocks), into the particle system's constants [obj+0x498]
// (+0x00..+0x3F the matrix, +0x80..+0xBF, +0x100 the origin, +0x10C, +0x46C, +0x4D0..+0x50F the
// previous matrix, +0x510 the cut). Nothing else in the second render writes them: without
// particles=1 the right eye's particles keep the left eye's camera; with it they get the left
// eye's again, since the fold (B3) leaves +0x850 and +0x550 the left eye's. particle_eye=1 (with
// particles=1) adds d to the position row (after +0x74F366) and to the origin (after
// +0x74F666), in the right eye's render only and only when r14 is the main camera.
// [guess] That these are the spec's "particle light planes": the planes made here are the only
// camera planes the particle code builds; no other particle lighting read of the camera was found.
inline constexpr uint32_t kParticleCamera = 0x74F2F0;
inline constexpr uint32_t kParticleCameraCall = 0x74E751;
inline constexpr uint32_t kParticleCameraPointer = 0x1EF09D8;
inline constexpr uint32_t kParticlePosition = 0x74F36E;  // after movups xmm10, [r14+0x880]
inline constexpr uint32_t kParticleOrigin = 0x74F66E;    // after movups xmm1, [r14+0x550]
inline constexpr Piece kParticlePieces[] = {
    {kParticleCamera, "4C 8B DC 55 57 41 56 49 8D AB C8 FB FF FF 48 81 EC 20 05 00 00"},
    {0x74F316, "4C 8B 35 ?? ?? ?? ?? 48 8B F9"},
    {0x74F366, "45 0F 10 96 80 08 00 00 45 0F 29 9B 78 FF FF FF 41 0F 5C FA"},
    {0x74F666, "41 0F 10 8E 50 05 00 00 F2 0F 11 89 00 01 00 00"},
    {0x74E746, "48 8B CF F3 0F 11 87 90 04 00 00 E8"},
};

template <typename Fetch>
bool CheckParticles(Fetch&& fetch) {
    for (const Piece& g : kParticlePieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    return RelTarget(0x74F316, 3, 7, fetch) == kParticleCameraPointer &&
           RelTarget(kParticleCameraCall, 1, 5, fetch) == kParticleCamera;
}

// --- 4. The used-up view constants (B12-A's view_bank=) [static] ----------------------------------
// The object +0x34B73D0 is a screen-tile list (32 x 32 pixel tiles: +0x781480, the tick's first
// call on it at +0x4C4509, sizes +0x320/+0x338 from the render size and frees the tile lists
// +0x358, zeroing +0x358/+0x360/+0x36C: in the simulation half, once a tick). Its render pass
// +0x77E910 (called at +0x60E7E0, in the render half) sets +0x1B0 (its constants) and +0x1D8,
// and makes this parity's indirect-argument buffer +0x1E0 + (counter & 1) * 0x20 again
// (+0x77EDD8 release, +0x77EDFC allocate); +0x77F440 (the tick's +0x4C5013, render half) fills
// them and zeroes +0x1B0 and +0x1D8 (+0x77F8E6): the only values the first render uses up;
// and the second render's own pass sets them again before its +0x77F440 reads them. So nothing
// of this object is used up for the second render; no restore is made. The spec's other
// windows (+0x2E8, +0x3270, +0x3318, +0x1EF1370, +0x1EF13B0) have no reader (B12-A); view_bank=
// stays the measurement.

// Every place of this workstream found or not (the selftest's and the log's).
// --- 5. The fog's composite (fix/ns-canopy-light) [static] ---------------------------------------------
// The composite +0x7414A0 (rbx the camera all through, from [[rdx]+8]) draws the fog into the
// picture: Final and Light (+0x9AE980 into its constants +0x368), the scattering's phase constants
// (+0x340, +0x344 from +0x9AEA70: the sun's light shafts), and ShadowAccum[1 - p], the sun's shadow
// accumulation the fog pass of this render just wrote (+0x741D6F: p = [+0x149F3FC], the 32-byte
// texture object at AA +0xF070 + (1 - p) * 0x20 loaded into xmm0, xmm1 with r15 the image base, at
// +0x741D93 stored to [rbp+0x10] and its index taken by +0x7E0EF0 into constants +0x3D8). It is
// the one reader of the Accum textures outside the fog pass (B12-D named only Final and Light).
// With fog_history=1 the right eye's own textures sit in the AA slots only while its fog pass runs
// (+0x63C2A3 .. +0x63D54B), so the right render's composite, later, reads the game's slot 1 - p
// back: with the parity flipped between the renders, that is the LEFT eye's ShadowAccum of the
// tick before (the left eye's pair is laid out so slot P holds its last write). The right eye's
// sun shafts are then drawn with the other eye's, older, shadowing: the canopy light the owner
// saw in the left eye only (2026-12-14).
// fog_composite=1: at +0x741D93 (the two loads done, `lea rcx, [rbp+0x10]`), in the composite of
// the render whose fog pass had the right eye's textures in (the same frame counter, the same
// parity), xmm0 and xmm1 get the right eye's texture of that slot as its pass left it.
inline constexpr uint32_t kComposite = 0x7414A0;
inline constexpr uint32_t kCompositeAccum = 0x741D6F;  // mov eax, 1; sub eax, [parity]; ...
inline constexpr uint32_t kCompositeRead = 0x741D93;   // lea rcx, [rbp+0x10] (the hook)
inline constexpr uint32_t kCompositeBase = 0x741AD8;   // lea r15, [image base]
inline constexpr uint32_t kCompositeCamera = 0x7416C2; // rax = [rax+8]; rbx = [rax] (the camera)
inline constexpr uint32_t kCompositeCut = 0x741E87;    // cmp byte [rbx+0x7DC], 0 (B13-cut pass 18)
inline constexpr Piece kCompositePieces[] = {
    {kComposite, "4C 8B DC 55 56 49 8D AB F8 FE FF FF 48 81 EC F8 01 00 00"},
    {kCompositeAccum, "B8 01 00 00 00 2B 05 ?? ?? ?? ?? 48 63 C8 48 C1 E1 05 42 0F 10 84 39 00 A0 39 "
                      "03 42 0F 10 8C 39 10 A0 39 03 48 8D 4D 10 0F 11 45 10 0F 11 4D 20 E8"},
    {kCompositeBase, "4C 8D 3D"},
    {kCompositeCamera, "48 8B 40 08 48 8B 18 48 8B CB"},
    {kCompositeCut, "80 BB DC 07 00 00 00"},
};
static_assert(kAaObject + kFogHistory == 0x339A000, "the composite reads ShadowAccum0/1 as the fog's slots");

template <typename Fetch>
bool CheckComposite(Fetch&& fetch) {
    for (const Piece& g : kCompositePieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    return RelTarget(kCompositeAccum + 5, 2, 6, fetch) == kFogParity &&
           RelTarget(kCompositeBase, 3, 7, fetch) == 0 &&  // r15 = the image's base
           RelTarget(kCompositeRead + 12, 1, 5, fetch) == 0x7E0EF0;
}

// What the right render's composite should read: the slot it reads (rcx = (1 - p) * 0x20) holds,
// in the right eye's pair as its own pass left it, the texture that pass wrote (slot 1 - p). Only
// the composite of that render: the same frame counter and the same parity as the pass.
enum class CompositeRead { NotOurs, Replace, BadSlot };
inline CompositeRead CompositeVerdict(bool rightPassThere, uint32_t passCounter, int passP,
                                      uint32_t counter, uint64_t rcx) {
    if (!rightPassThere || passCounter != counter) return CompositeRead::NotOurs;
    if (rcx != 0 && rcx != 0x20) return CompositeRead::BadSlot;
    const int slot = static_cast<int>(rcx >> 5);
    if (slot != 1 - (passP & 1)) return CompositeRead::NotOurs;  // the other parity: not that render
    return CompositeRead::Replace;
}

struct Places {
    bool fog = false;
    bool proxy = false;
    bool particles = false;
    bool composite = false;  // fix/ns-canopy-light
};

template <typename Fetch>
Places CheckPlaces(Fetch&& fetch) {
    Places p;
    p.fog = CheckFog(fetch);
    p.proxy = CheckProxy(fetch);
    p.particles = CheckParticles(fetch);
    p.composite = p.fog && CheckComposite(fetch);
    return p;
}

}  // namespace tsv::syncstereo::finish
