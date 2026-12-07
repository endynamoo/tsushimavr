#pragma once

// Native stereo by rendering twice per game tick (docs/NATIVE-STEREO.md part B). No game or
// Windows code here, so it is tested on its own (tests/sync_stereo_selftest.cpp);
// SyncStereoGame.cpp hooks the game with it.
//
// The idea (the clean-room spec, our own disassembly of build v1053.9.1110.1020): the game's
// tick (+0x4C47E0) simulates once and renders once, and ends its render with the frame end
// (+0x577980, called at +0x4C507C, returning to +0x4C5081). Right after that call the render
// half of the tick can run a second time, with the game's clock frozen and the camera posed for
// the other eye: both eyes from the same moment. The camera is the main view (+0x1EF09D0); its
// vtable slot 43 (+0x808180) builds the view-projection the renderer uses from the world
// matrix (+0x140) and the projection (+0x200), and hands it to +0x807010, which stores the
// origin (+0x550), the relative view-projection (+0x430) and the absolute one (+0x240).
//
// The switch: native_stereo.txt (the same file as the depth reprojection, NativeStereo.h), with
// a word on a line of its own:
//   probe   read only: per frame, the camera's fields and both eyes' intended view and
//           projection are logged ("sync stereo: probe ...")
//   on      the second render (part B, phase 2; the first gate: see docs/NATIVE-STEREO.md)
//   off     nothing (the same as no word)
// Its hooks are only installed when the word is there at game start.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>

#include "core/SigScan.h"

namespace tsv::syncstereo {

// --- The switch -------------------------------------------------------------------------------

enum class Mode : uint8_t { Off, Probe, On };

struct Settings {
    bool there = false;   // native_stereo.txt is there
    Mode mode = Mode::Off;
    int probeFrames = 300;  // frames logged after each change of the file (probe_frames=)
    int probeEvery = 1;     // every Nth frame of those (probe_every=)
    bool eyes = false;      // on: the second render gets the right eye (eyes=1); else the same
                            // camera as the first (the first gate: an unchanged picture)
    bool particles = false; // on: the particle step runs in the second render too (particles=1)
};

inline const char* ModeName(Mode m) {
    return m == Mode::Probe ? "probe" : m == Mode::On ? "on" : "off";
}

inline std::string LowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// A word alone on its line (`probe`, `on`, `off`), or `sync=probe` / `sync on`; then the
// keys above. '#' starts a comment. The depth reprojection's own lines (depth_state= ...) are
// left to NativeStereo.h and ignored here. The last mode word wins.
inline Settings ParseSwitch(bool there, const std::string& text) {
    Settings s;
    s.there = there;
    if (!there) return s;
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
            const size_t last = line.find_last_not_of(" \t");
            line.resize(last + 1);
            std::string key = line, value;
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                value = from == std::string::npos ? std::string() : line.substr(from);
            }
            const auto modeOf = [](const std::string& w, Mode* m) {
                if (w == "probe") *m = Mode::Probe;
                else if (w == "on") *m = Mode::On;
                else if (w == "off") *m = Mode::Off;
                else return false;
                return true;
            };
            const char* v = value.c_str();
            char* stop = nullptr;
            Mode m{};
            if (value.empty() && modeOf(key, &m)) {
                s.mode = m;
            } else if (key == "sync" && modeOf(value, &m)) {
                s.mode = m;
            } else if (key == "probe_frames") {
                const long n = std::strtol(v, &stop, 10);
                if (stop != v && n >= 1 && n <= 100000) s.probeFrames = static_cast<int>(n);
            } else if (key == "probe_every") {
                const long n = std::strtol(v, &stop, 10);
                if (stop != v && n >= 1 && n <= 1000) s.probeEvery = static_cast<int>(n);
            } else if (key == "eyes") {
                s.eyes = value[0] == '1' || value == "on" || value == "yes";
            } else if (key == "particles") {
                s.particles = value[0] == '1' || value == "on" || value == "yes";
            }
        }
        if (end == text.size()) break;
    }
    return s;
}

// True when the file only asks for this (a mode word and no depth_state= line): the depth
// reprojection (MainDepth.cpp) then stays wholly off, as with no file.
inline bool SyncOnly(const std::string& text) {
    const Settings s = ParseSwitch(true, text);
    return s.mode != Mode::Off && LowerAscii(text).find("depth_state") == std::string::npos;
}

// --- The game: build v1053.9.1110.1020 (each checked by bytes at install, below) ------------

// Globals.
inline constexpr uint32_t kMainCamera = 0x1EF09D0;   // pointer to the main camera (View)
inline constexpr uint32_t kCameraVtable = 0x1155820;  // its class
inline constexpr uint32_t kCameraVtable2 = 0x1195E28; // a second camera class, same slot 43
inline constexpr uint32_t kFrameCounter = 0x1A06750;  // u32, the tick adds 1 first
inline constexpr uint32_t kRenderFrame = 0x149F3F0;   // frame begin's and frame end's object
inline constexpr uint32_t kGameObject = 0x1ED1FD0;    // the game (the tick's "F")
inline constexpr uint32_t kGameClock = 0x149EDF0;     // the clock's floats (GameClockObject)
// Functions and places in them.
inline constexpr uint32_t kFrustum = 0x808180;        // camera slot 43
inline constexpr int kFrustumSlot = 43;
inline constexpr uint32_t kSetViewProj = 0x807010;    // (camera, origin[4], relative VP[16])
inline constexpr uint32_t kViewProjReturn = 0x808353; // slot 43's call of it returns here
inline constexpr uint32_t kUpdateWorld = 0x808660;    // +0x100 -> +0x140, copy at +0x850
inline constexpr uint32_t kTemporal = 0x809360;       // once per camera per tick
inline constexpr uint32_t kStorePrev = 0x808A40;      // current -> previous fields
inline constexpr uint32_t kRebuildProjection = 0x8083A0;
inline constexpr uint32_t kWindowMatrix = 0x804E50;   // +0x694's rect -> the matrix after P
inline constexpr uint32_t kSetCut = 0x806D80;         // writes the cut word and byte
inline constexpr uint32_t kGameTick = 0x4C47E0;
inline constexpr uint32_t kFrameBegin = 0x577A80;     // (render frame, 3)
inline constexpr uint32_t kFrameEnd = 0x577980;       // (render frame): the CPU frame's end
inline constexpr uint32_t kWorldMode = 0x5A05B0;      // movzx eax, byte [rcx+0x80F09]; ret
// In the tick (deltas from kGameTick, checked as one with it).
inline constexpr uint32_t kFrameBeginSite = 0x4C49AB;  // mov edx,3; lea rcx; call FrameBegin
inline constexpr uint32_t kFrameBeginReturn = 0x4C49BC;
inline constexpr uint32_t kWorldModeSite = 0x4C5060;   // lea rcx,F; call WorldMode; cmp al,2
inline constexpr uint32_t kFrameEndSite = 0x4C5075;    // lea rcx; call FrameEnd
inline constexpr uint32_t kFrameEndReturn = 0x4C5081;  // xor edx,edx; lea rcx,F; call ...

// The camera's fields (row-vector matrices, Z up, cm).
inline constexpr uint32_t kPose = 0x100;          // SetPose's matrix
inline constexpr uint32_t kWorld = 0x140;         // rows forward, left, up, position
inline constexpr uint32_t kPrevBlock = 0x180;     // previous +0x100 and +0x140 (0x80)
inline constexpr uint32_t kProjection = 0x200;    // P, reverse-Z, jitter in P20/P21
inline constexpr uint32_t kViewProjAbs = 0x240;   // absolute VP (rows)
inline constexpr uint32_t kPrevViewProj = 0x380;  // previous relative VP
inline constexpr uint32_t kViewProjRel = 0x430;   // relative VP: rotation and projection
inline constexpr uint32_t kViewProjInverse = 0x4B0;
inline constexpr uint32_t kOrigin = 0x550;        // the origin the relative matrices use
inline constexpr uint32_t kPrevOrigin = 0x560;
inline constexpr uint32_t kNear = 0x664;
inline constexpr uint32_t kFar = 0x668;
inline constexpr uint32_t kFov = 0x670;           // vertical FOV (radians)
inline constexpr uint32_t kPrevFov = 0x674;
inline constexpr uint32_t kAspect = 0x67C;
inline constexpr uint32_t kTanH = 0x680;
inline constexpr uint32_t kTanV = 0x684;
inline constexpr uint32_t kWindow = 0x694;        // rect x0 y0 x1 y1, (-1,-1,1,1) unjittered
inline constexpr uint32_t kCut = 0x7D8;           // int: a cut, history is dropped
inline constexpr uint32_t kCutByte = 0x7DC;
inline constexpr uint32_t kCullWorld = 0x850;     // the game's +0x140, kept for culling
inline constexpr uint32_t kCameraBytes = 0x8D0;

// --- Byte checks ------------------------------------------------------------------------------

// One piece of a function that must be as written: `pattern` at function + `delta`.
struct Piece {
    uint32_t delta;
    const char* pattern;
};

// Every function and place the probe and the second render use, by its name in
// tools/signature_targets.txt (so SyncStereoGame.cpp can find a moved one by its signature).
enum Target : int {
    kTFrustum,
    kTSetViewProj,
    kTTemporal,
    kTStorePrev,
    kTUpdateWorld,
    kTRebuild,
    kTWindowMatrix,
    kTSetCut,
    kTGameTick,
    kTFrameBegin,
    kTFrameEnd,
    kTWorldMode,
    kTargets
};

struct TargetInfo {
    const char* name;  // in tools/signature_targets.txt and core/Signatures.h
    uint32_t rva;      // on build v1053.9.1110.1020
    const Piece* pieces;
    size_t count;
};

// slot 43: reads +0x210 +0x160 +0x200 +0x140 +0x220 +0x230 +0x170, passes the origin at
// [rsp+0x20] and the relative VP at [rsp+0x30], calls +0x807010 (delta 0x1CE).
inline constexpr Piece kFrustumPieces[] = {
    {0x000, "48 8B C4 48 81 EC 08 01 00 00"},
    {0x053, "0F 10 B9 10 02 00 00 0F 28 CB 0F 54 89 60 01 00 00 44 0F 28 DC 0F 10 B1 00 02 00 00 "
            "0F 28 D3 0F 54 91 40 01 00 00 44 0F 10 89 20 02 00 00 44 0F 10 91 30 02 00 00 44 0F "
            "10 A9 70 01 00 00"},
    {0x1A1, "4C 8D 44 24 30"},
    {0x1AA, "48 8D 54 24 20"},
    {0x1CE, "E8 ?? ?? ?? ?? 48 8B 4C 24 70"},
};
inline constexpr uint32_t kFrustumCall = 0x1CE;  // the call of SetViewProj
// +0x807010: origin -> +0x550, VP -> +0x430.., its inverse -> +0x4B0, absolute -> +0x240.
inline constexpr Piece kSetViewProjPieces[] = {
    {0x000, "48 8B C4 48 89 58 10 55 56 57 48 81 EC D0 00 00 00"},
    {0x042, "0F 10 02 48 8B FA 0F 11 81 50 05 00 00 48 8D 91 B0 04 00 00 41 0F 10 00 48 8B E9 0F "
            "11 81 30 04 00 00"},
    {0x20B, "0F 11 95 40 02 00 00"},
};
// +0x809360: the cut word (+0x7D8) first; +0x694 saved, then slots 42 and 43.
inline constexpr Piece kTemporalPieces[] = {
    {0x000, "48 8B C4 48 89 58 10 57 48 81 EC B0 01 00 00"},
    {0x052, "83 B9 D8 07 00 00 00"},
    {0x632, "44 0F 10 8B 94 06 00 00"},
    {0x64D, "FF 90 50 01 00 00"},
    {0x659, "FF 90 58 01 00 00"},
};
// +0x808A40: +0x140 -> +0x1C0, +0x430 -> +0x380, +0x550 -> +0x560, +0x670 -> +0x674.
inline constexpr Piece kStorePrevPieces[] = {
    {0x000, "0F 10 81 40 01 00 00 8B 81 70 06 00 00 0F 11 81 C0 01 00 00"},
    {0x076, "0F 10 81 30 04 00 00 0F 11 81 80 03 00 00"},
    {0x0ED, "0F 11 81 60 05 00 00 89 81 74 06 00 00 C3"},
};
// +0x808660: the world matrix (+0x140) and its copy for culling (+0x850), then slot 43.
inline constexpr Piece kUpdateWorldPieces[] = {
    {0x000, "48 8B C4 53 48 81 EC 10 01 00 00"},
    {0x2FC, "0F 11 BB 40 01 00 00"},
    {0x35E, "0F 11 BB 50 08 00 00"},
    {0x392, "FF 90 58 01 00 00"},
};
// +0x8083A0: P from tanH (+0x680), tanV (+0x684), near (+0x664), far (+0x668), then times the
// window's matrix (+0x694 through +0x804E50, delta 0x138).
inline constexpr Piece kRebuildPieces[] = {
    {0x000, "48 8B C4 53 48 81 EC E0 00 00 00"},
    {0x06A, "F3 0F 5E 89 80 06 00 00"},
    {0x090, "F3 0F 5E 89 84 06 00 00"},
    {0x0B2, "F3 0F 10 A1 64 06 00 00 F3 0F 10 99 68 06 00 00"},
    {0x127, "0F 10 81 94 06 00 00"},
    {0x138, "E8 ?? ?? ?? ??"},
};
inline constexpr uint32_t kRebuildWindowCall = 0x138;
inline constexpr Piece kWindowMatrixPieces[] = {
    {0x000, "48 89 5C 24 10 57 48 83 EC 50 48 8B D9 48 8B FA"},
};
// +0x806D80(camera, cut): 0 clears the word (+0x7D8) and the byte (+0x7DC).
inline constexpr Piece kSetCutPieces[] = {
    {0x000, "40 53 48 81 EC 80 00 00 00"},
    {0x01F, "89 91 D8 07 00 00 88 91 DC 07 00 00"},
};
// The tick: `inc dword [frame counter]` first; frame begin's call (delta 0x1CB), the world's
// mode (0x880) and frame end's call (0x895), then `xor edx, edx` where frame end returns.
inline constexpr Piece kGameTickPieces[] = {
    {0x000, "48 89 5C 24 08 57 48 81 EC C0 00 00 00 FF 05 ?? ?? ?? ??"},
    {0x1CB, "BA 03 00 00 00 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ??"},
    {0x880, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 3C 02 72 05 E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? "
            "E8 ?? ?? ?? ?? 33 D2 48 8D 0D ?? ?? ?? ??"},
};
inline constexpr uint32_t kTickCounterInc = 0x00D;   // ff 05 rel32 (6 bytes)
inline constexpr uint32_t kTickBeginLea = 0x1D0;     // lea rcx, render frame
inline constexpr uint32_t kTickBeginCall = 0x1D7;    // call frame begin
inline constexpr uint32_t kTickModeLea = 0x880;      // lea rcx, the game
inline constexpr uint32_t kTickModeCall = 0x887;     // call the world's mode
inline constexpr uint32_t kTickEndLea = 0x895;       // lea rcx, render frame
inline constexpr uint32_t kTickEndCall = 0x89C;      // call frame end
inline constexpr uint32_t kTickEndReturn = 0x8A1;    // the hook's place (9 bytes, no jump in)
inline constexpr uint32_t kTickAfterEndLea = 0x8A3;  // lea rcx, the game
inline constexpr Piece kFrameBeginPieces[] = {
    {0x000, "40 53 48 83 EC 20 83 CA 10 48 8B D9 89 51 04"},
};
inline constexpr Piece kFrameEndPieces[] = {
    {0x000, "48 89 5C 24 10 57 48 83 EC 20 0F B7 05"},
};
// The world's mode: 2 and up is a 3D world (not menus, videos or loading).
inline constexpr Piece kWorldModePieces[] = {
    {0x000, "0F B6 81 ?? ?? ?? ?? C3"},
};

inline constexpr TargetInfo kTargetInfo[kTargets] = {
    {"CameraFrustum", kFrustum, kFrustumPieces, std::size(kFrustumPieces)},
    {"SetViewProjFrustum", kSetViewProj, kSetViewProjPieces, std::size(kSetViewProjPieces)},
    {"CameraTemporal", kTemporal, kTemporalPieces, std::size(kTemporalPieces)},
    {"CameraStorePrev", kStorePrev, kStorePrevPieces, std::size(kStorePrevPieces)},
    {"CameraUpdateWorld", kUpdateWorld, kUpdateWorldPieces, std::size(kUpdateWorldPieces)},
    {"RebuildProjection", kRebuildProjection, kRebuildPieces, std::size(kRebuildPieces)},
    {"WindowMatrix", kWindowMatrix, kWindowMatrixPieces, std::size(kWindowMatrixPieces)},
    {"CameraSetCut", kSetCut, kSetCutPieces, std::size(kSetCutPieces)},
    {"GameTick", kGameTick, kGameTickPieces, std::size(kGameTickPieces)},
    {"FrameBegin", kFrameBegin, kFrameBeginPieces, std::size(kFrameBeginPieces)},
    {"FrameEnd", kFrameEnd, kFrameEndPieces, std::size(kFrameEndPieces)},
    {"WorldMode", kWorldMode, kWorldModePieces, std::size(kWorldModePieces)},
};

inline bool Matches(const uint8_t* bytes, const char* pattern) {
    sigs::Pattern p;
    if (!bytes || !sigs::Parse(pattern, p)) return false;
    for (size_t i = 0; i < p.bytes.size(); ++i) {
        if (p.keep[i] && bytes[i] != p.bytes[i]) return false;
    }
    return true;
}

inline size_t PatternSize(const char* pattern) {
    sigs::Pattern p;
    return sigs::Parse(pattern, p) ? p.bytes.size() : 0;
}

inline int32_t Int32At(const uint8_t* p) {
    int32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

// Every piece of a target at `rva`. `fetch(rva, size)` returns the image's bytes, or nullptr.
template <typename Fetch>
bool PiecesAt(const TargetInfo& t, uint32_t rva, Fetch&& fetch) {
    if (!rva) return false;
    for (size_t i = 0; i < t.count; ++i) {
        const size_t n = PatternSize(t.pieces[i].pattern);
        if (!n || !Matches(fetch(rva + t.pieces[i].delta, n), t.pieces[i].pattern)) return false;
    }
    return true;
}

// The target of a rel32 at `rva + dispAt` of an instruction `size` long at `rva`, or 0.
template <typename Fetch>
uint32_t RelTarget(uint32_t rva, uint32_t dispAt, uint32_t size, Fetch&& fetch) {
    const uint8_t* p = fetch(rva + dispAt, 4);
    if (!p) return 0;
    return static_cast<uint32_t>(static_cast<int64_t>(rva) + size + Int32At(p));
}

// What was found: each target's place (0 = not as written), and what the code itself says.
struct Found {
    uint32_t at[kTargets] = {};
    bool ok[kTargets] = {};
    // Read from the code.
    uint32_t frameCounter = 0;   // the tick's inc
    uint32_t renderFrame = 0;    // frame begin's and frame end's argument
    uint32_t gameObject = 0;     // the world's mode's argument
    uint32_t worldModeAt = 0;    // the byte the world's mode reads (+0x80F09)
    uint32_t frameEndReturn = 0; // where frame end returns into the tick
    uint32_t frameBeginReturn = 0;
    uint32_t viewProjReturn = 0; // where slot 43's call of SetViewProj returns
    // The links between them, each checked.
    bool frustumCallsSetViewProj = false;
    bool rebuildCallsWindow = false;
    bool tickCallsFrameBegin = false;
    bool tickCallsWorldMode = false;
    bool tickCallsFrameEnd = false;
    bool tickArgsAgree = false;  // frame begin and frame end take the same object
    // The probe needs the camera functions; the second render needs everything.
    bool CameraOk() const {
        return ok[kTFrustum] && ok[kTSetViewProj] && ok[kTTemporal] && ok[kTStorePrev] &&
               frustumCallsSetViewProj;
    }
    bool TickOk() const {
        return ok[kTGameTick] && ok[kTFrameBegin] && ok[kTFrameEnd] && ok[kTWorldMode] &&
               tickCallsFrameBegin && tickCallsWorldMode && tickCallsFrameEnd && tickArgsAgree &&
               frameCounter && gameObject && worldModeAt && frameEndReturn;
    }
    bool ProbeOk() const { return CameraOk() && TickOk(); }
    bool AllOk() const {
        bool all = ProbeOk() && rebuildCallsWindow;
        for (int i = 0; i < kTargets; ++i) all = all && ok[i];
        return all;
    }
};

// Checks every target at `places[i]` (each found by the caller: at its pinned place, else by
// its signature), then the links between them. Nothing is trusted that was not checked.
template <typename Fetch>
Found Follow(const uint32_t (&places)[kTargets], Fetch&& fetch) {
    Found f;
    for (int i = 0; i < kTargets; ++i) {
        f.ok[i] = PiecesAt(kTargetInfo[i], places[i], fetch);
        f.at[i] = f.ok[i] ? places[i] : 0;
    }
    if (f.ok[kTFrustum] && f.ok[kTSetViewProj]) {
        const uint32_t call = f.at[kTFrustum] + kFrustumCall;
        f.frustumCallsSetViewProj = RelTarget(call, 1, 5, fetch) == f.at[kTSetViewProj];
        f.viewProjReturn = f.frustumCallsSetViewProj ? call + 5 : 0;
    }
    if (f.ok[kTRebuild] && f.ok[kTWindowMatrix]) {
        f.rebuildCallsWindow =
            RelTarget(f.at[kTRebuild] + kRebuildWindowCall, 1, 5, fetch) == f.at[kTWindowMatrix];
    }
    if (f.ok[kTGameTick]) {
        const uint32_t tick = f.at[kTGameTick];
        f.frameCounter = RelTarget(tick + kTickCounterInc, 2, 6, fetch);
        const uint32_t beginArg = RelTarget(tick + kTickBeginLea, 3, 7, fetch);
        const uint32_t endArg = RelTarget(tick + kTickEndLea, 3, 7, fetch);
        f.tickArgsAgree = beginArg != 0 && beginArg == endArg;
        f.renderFrame = f.tickArgsAgree ? endArg : 0;
        f.gameObject = RelTarget(tick + kTickModeLea, 3, 7, fetch);
        const uint32_t afterEnd = RelTarget(tick + kTickAfterEndLea, 3, 7, fetch);
        if (afterEnd != f.gameObject) f.gameObject = 0;  // both must be the game
        if (f.ok[kTFrameBegin]) {
            f.tickCallsFrameBegin =
                RelTarget(tick + kTickBeginCall, 1, 5, fetch) == f.at[kTFrameBegin];
            f.frameBeginReturn = f.tickCallsFrameBegin ? tick + kTickBeginCall + 5 : 0;
        }
        if (f.ok[kTWorldMode]) {
            f.tickCallsWorldMode =
                RelTarget(tick + kTickModeCall, 1, 5, fetch) == f.at[kTWorldMode];
            const uint8_t* disp = fetch(f.at[kTWorldMode] + 3, 4);
            f.worldModeAt = disp ? static_cast<uint32_t>(Int32At(disp)) : 0;
        }
        if (f.ok[kTFrameEnd]) {
            f.tickCallsFrameEnd = RelTarget(tick + kTickEndCall, 1, 5, fetch) == f.at[kTFrameEnd];
            f.frameEndReturn = f.tickCallsFrameEnd ? tick + kTickEndReturn : 0;
        }
    }
    return f;
}

// --- The math ---------------------------------------------------------------------------------
// Row vectors: p' = p * M, M[row * 4 + column].

inline void Multiply(const float a[16], const float b[16], float out[16]) {
    float r[16];
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            r[i * 4 + j] = a[i * 4 + 0] * b[0 * 4 + j] + a[i * 4 + 1] * b[1 * 4 + j] +
                           a[i * 4 + 2] * b[2 * 4 + j] + a[i * 4 + 3] * b[3 * 4 + j];
        }
    }
    std::memcpy(out, r, sizeof(r));
}

// What slot 43 hands to SetViewProj (read from +0x808180): the world matrix's rotation only
// (rows forward F, left L, up U; right R = -L), as the view's columns x = right, y = up,
// z = forward, times the projection. The origin is the world matrix's position (+0x170).
inline void RelativeViewProj(const float world[16], const float projection[16], float out[16]) {
    float view[16] = {};
    for (int r = 0; r < 3; ++r) {
        view[r * 4 + 0] = -world[4 + r];  // right
        view[r * 4 + 1] = world[8 + r];   // up
        view[r * 4 + 2] = world[0 + r];   // forward
    }
    view[15] = 1.0f;
    Multiply(view, projection, out);
}

// Clip coordinates of a world point for a relative VP and its origin.
inline void Clip(const float vp[16], const float origin[3], const float p[3], float clip[4]) {
    const float d[3] = {p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]};
    for (int j = 0; j < 4; ++j) {
        clip[j] = d[0] * vp[j] + d[1] * vp[4 + j] + d[2] * vp[8 + j] + vp[12 + j];
    }
}

// The right eye kept at the LEFT eye's origin (everything the first render gathered is relative
// to it): the eye's offset d = right - left goes into the relative VP as a translation,
// T(-d) * VP, so that the origin plus this VP is the true right eye.
inline void FoldOffset(const float vp[16], const float d[3], float out[16]) {
    float r[16];
    std::memcpy(r, vp, sizeof(r));
    for (int j = 0; j < 4; ++j) {
        r[12 + j] = vp[12 + j] - d[0] * vp[j] - d[1] * vp[4 + j] - d[2] * vp[8 + j];
    }
    std::memcpy(out, r, sizeof(r));
}

// One eye's view: the centre view moved along its left row (cm), parallel, never toed in
// (as cameramath::EyeView). eye 0 is the left.
inline void EyeWorld(const float centre[16], int eye, float halfIpdCm, float out[16]) {
    std::memcpy(out, centre, 16 * sizeof(float));
    const float left = eye == 0 ? halfIpdCm : -halfIpdCm;
    for (int i = 0; i < 3; ++i) out[12 + i] += centre[4 + i] * left;
}

// Checks the game's projection is as RebuildProjection makes it: scales on the diagonal,
// P23 = s = +1 or -1, P33 = 0.
inline bool ProjectionAsExpected(const float p[16]) {
    const float s = p[11];
    return std::isfinite(p[0]) && std::isfinite(p[5]) && p[0] > 1.0e-3f && p[5] > 1.0e-3f &&
           std::fabs(std::fabs(s) - 1.0f) < 1.0e-4f && std::fabs(p[15]) < 1.0e-6f;
}

// One eye's off-axis projection: the game's depth rows kept, x and y from the eye's tangents
// (tan[0] left and tan[3] down negative, tan[1] right and tan[2] up positive), and the game's
// own off-centre terms (its TAA jitter, from the window +0x694) added back. False, and `out`
// left alone, when the game's projection is not as expected or the tangents are not a frustum.
inline bool EyeProjection(const float game[16], const float tan[4], float out[16]) {
    const float l = tan[0], r = tan[1], u = tan[2], d = tan[3];
    if (!ProjectionAsExpected(game) || !(r - l > 1.0e-3f) || !(u - d > 1.0e-3f)) return false;
    const float s = game[11];
    std::memcpy(out, game, 16 * sizeof(float));
    out[0] = 2.0f / (r - l);
    out[5] = 2.0f / (u - d);
    out[8] = -s * (r + l) / (r - l) + game[8];
    out[9] = -s * (u + d) / (u - d) + game[9];
    return true;
}

// The half-angle tangents that cover both eyes (for the camera's +0x680/+0x684).
inline void UnionTangents(const float left[4], const float right[4], float* tanH, float* tanV) {
    *tanH = std::fmax(std::fmax(std::fabs(left[0]), std::fabs(left[1])),
                      std::fmax(std::fabs(right[0]), std::fabs(right[1])));
    *tanV = std::fmax(std::fmax(std::fabs(left[2]), std::fabs(left[3])),
                      std::fmax(std::fabs(right[2]), std::fabs(right[3])));
}

// The largest difference between two matrices.
inline float MaxDiff(const float a[16], const float b[16]) {
    float m = 0.0f;
    for (int i = 0; i < 16; ++i) m = std::fmax(m, std::fabs(a[i] - b[i]));
    return m;
}

}  // namespace tsv::syncstereo
