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
//   on      the second render (part B, phase 2): both eyes in one tick (eyes=0: the first
//           gate, the same camera twice; see docs/NATIVE-STEREO.md)
//   off     nothing (the same as no word)
// Its hooks are only installed when the word is there at game start.
// `on fallback` (or `fallback` on a line of its own): when `on` cannot run, the eyes alternate
// (AER) for the rest of the run, with a message in the headset. Without it (the owner's
// default, 2026-12-09) the game says why and closes (FailStep, below): "people would think
// they have it on and they don't".

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>

#include "core/SigScan.h"
#include "game/NativeStereoFailure.h"

namespace tsv::syncstereo {

// --- The switch -------------------------------------------------------------------------------

enum class Mode : uint8_t { Off, Probe, On };

struct Settings {
    bool there = false;   // native_stereo.txt is there
    Mode mode = Mode::Off;
    int probeFrames = 300;  // frames logged after each change of the file (probe_frames=)
    int probeEvery = 1;     // every Nth frame of those (probe_every=)
    bool eyes = true;       // on: the second render is the right eye (the default since
                            // 2026-12-08); eyes=0 gives it the same camera as the first (the
                            // first gate: an unchanged picture, two presents per tick)
    bool particles = false; // on: the particle step runs in the second render too (particles=1)
    bool eyeHistory = false;  // on: each eye's previous camera banked (eye_history=1); off: the
                              // previous camera is the other eye's, as the shared TAA history
                              // texture is (see docs/NATIVE-STEREO.md B5)
    int waitMs = 3;           // on: how long the second render waits for the job scheduler to
                              // finish before it skips a tick (wait_ms=0..8)
    bool fallback = false;    // `on fallback`: a failure falls back to AER instead of closing
    bool shadowFrameLeft = true;  // shadow_frame=left (the default): the second render keeps the
                                  // left eye's shadow frame; shadow_frame=each: it makes its own
                                  // (the old way; kShadowFrameSite below)
    // 2026-12-11, each its own word, all off by default (docs/NATIVE-STEREO.md B11):
    bool gpuWait = false;     // gpu_wait=1: before the second render, wait (at most
                              // kGpuWaitMostMs) until the GPU has done all the game's work so
                              // far on its present queue: the left eye drawn before the right
                              // eye's CPU half rewrites the buffers both share
    bool skinWait = false;    // skin_wait=1: skip a tick's second render while a skinned object
                              // of the bone job's list is not ready (its +0x3B byte 0); without
                              // it such ticks are only counted
    uint8_t historyCut = 0;   // history_cut=none|right|both (HistoryCut): a camera cut written
                              // before the right eye's render (right) or before both eyes'
                              // (both), so the game's temporal passes start over instead of
                              // blending the other eye's last image
    bool cascadesLeft = true;     // cascades=left (the default): the second render's sun cascades
                                  // are put back to the left eye's fit; cascades=each: its own
                                  // (kCascadeFitDone below)
    bool shadowMapsLeft = false;  // shadow_maps=left: the second render does not draw the sun's
                                  // cascade maps again, the right eye samples the left eye's;
                                  // shadow_maps=each (the default): drawn again (kCascadeSubmit)
};

// history_cut= (Settings::historyCut).
enum class HistoryCut : uint8_t { None = 0, Right = 1, Both = 2 };

inline const char* HistoryCutName(uint8_t c) {
    return c == static_cast<uint8_t>(HistoryCut::Right)  ? "right"
           : c == static_cast<uint8_t>(HistoryCut::Both) ? "both"
                                                         : "none";
}

// Whether a camera cut is written before a render: phase 0 the first render (the left eye),
// 1 the second (the right eye).
inline bool CutsBefore(uint8_t c, int phase) {
    return c == static_cast<uint8_t>(HistoryCut::Both) ||
           (c == static_cast<uint8_t>(HistoryCut::Right) && phase == 1);
}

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
            // `fallback` after the mode word (`on fallback`, `sync on fallback`) or alone; `quit`
            // the same way turns it off again (the default).
            const auto tail = [&s](const std::string& w) {
                if (w == "fallback") s.fallback = true;
                else if (w == "quit") s.fallback = false;
                else return false;
                return true;
            };
            std::string head = value, rest;
            const size_t gap = value.find_first_of(" \t");
            if (gap != std::string::npos) {
                head = value.substr(0, gap);
                const size_t from = value.find_first_not_of(" \t", gap);
                rest = from == std::string::npos ? std::string() : value.substr(from);
            }
            if (value.empty() && modeOf(key, &m)) {
                s.mode = m;
            } else if (value.empty() && tail(key)) {
            } else if (modeOf(key, &m) && tail(value)) {
                s.mode = m;
            } else if (key == "sync" && modeOf(value, &m)) {
                s.mode = m;
            } else if (key == "sync" && modeOf(head, &m) && tail(rest)) {
                s.mode = m;
            } else if (key == "probe_frames") {
                const long n = std::strtol(v, &stop, 10);
                if (stop != v && n >= 1 && n <= 100000) s.probeFrames = static_cast<int>(n);
            } else if (key == "probe_every") {
                const long n = std::strtol(v, &stop, 10);
                if (stop != v && n >= 1 && n <= 1000) s.probeEvery = static_cast<int>(n);
            } else if (key == "eyes") {
                s.eyes = !(value.empty() || value[0] == '0' || value == "off" || value == "no");
            } else if (key == "particles") {
                s.particles = value[0] == '1' || value == "on" || value == "yes";
            } else if (key == "eye_history") {
                s.eyeHistory = value[0] == '1' || value == "on" || value == "yes";
            } else if (key == "shadow_frame") {
                if (value == "left" || value == "1" || value == "on") {
                    s.shadowFrameLeft = true;
                } else if (value == "each" || value == "0" || value == "off") {
                    s.shadowFrameLeft = false;
                }
            } else if (key == "gpu_wait") {
                s.gpuWait = value[0] == '1' || value == "on" || value == "yes";
            } else if (key == "skin_wait") {
                s.skinWait = value[0] == '1' || value == "on" || value == "yes";
            } else if (key == "history_cut") {
                if (value == "none" || value == "0" || value == "off") {
                    s.historyCut = static_cast<uint8_t>(HistoryCut::None);
                } else if (value == "right") {
                    s.historyCut = static_cast<uint8_t>(HistoryCut::Right);
                } else if (value == "both") {
                    s.historyCut = static_cast<uint8_t>(HistoryCut::Both);
                }
            } else if (key == "cascades") {
                if (value == "left" || value == "1" || value == "on") {
                    s.cascadesLeft = true;
                } else if (value == "each" || value == "0" || value == "off") {
                    s.cascadesLeft = false;
                }
            } else if (key == "shadow_maps") {
                if (value == "left" || value == "1" || value == "on") {
                    s.shadowMapsLeft = true;
                } else if (value == "each" || value == "0" || value == "off") {
                    s.shadowMapsLeft = false;
                }
            } else if (key == "wait_ms") {
                const long n = std::strtol(v, &stop, 10);
                if (stop != v && n >= 0 && n <= 8) s.waitMs = static_cast<int>(n);
            }
        }
        if (end == text.size()) break;
    }
    return s;
}

// --- No silent fall-back (the owner, 2026-12-09) -----------------------------------------------
// "Native stereo is falling back to AER. When native stereo is on and it doesn't work, we
// should kick out - quit the game and show an error message - because people would think they
// have it on and they don't." Bout 249: a start found native_stereo_try.txt left by a start
// three starts back (its second render ran once, then only menus, and nothing ever cleared it;
// two flat starts came between), took it for a crash, and ran the whole session in AER with
// only a warning in the log every 10 s.
//
// So, with native_stereo.txt `on`:
// - a failure (the calls not found, a fault, the health after its pauses, the crash guard
//   twice, the pairs stopped) is told: a message in the headset and a Windows message box,
//   the reason in native_stereo_failed.txt for the launcher, then the game closes (WM_CLOSE).
//   `on fallback` keeps the old way (AER for the run), with the headset's message.
// - the crash guard (native_stereo_try.txt) names its start (tsushimavr_progress.txt's
//   started=) and how many starts in a row it stopped (tries=). Found at the next start it
//   counts only when that start was the last one and did not close normally; then it tries
//   again once, with a message, and fails at the second (DecideGuard).
// - the guard goes once the second render ran kGuardClearRuns times (about 20 s of pairs),
//   not after a minute that had to end with a pair in it.

enum class FailStep : uint8_t { Quit, FallBack };

inline FailStep StepOnFail(bool fallbackWord) {
    return fallbackWord ? FailStep::FallBack : FailStep::Quit;
}

inline constexpr int kGuardMostTries = 2;          // starts in a row that stopped: fail
inline constexpr uint64_t kGuardClearRuns = 1200;  // second renders that clear the guard

struct Guard {
    bool there = false;
    int tries = 0;         // starts in a row whose second render stopped in the guard (1 the first)
    std::string started;   // the start that wrote it (tsushimavr_progress.txt started=)
};

inline std::string GuardText(int tries, const std::string& started) {
    return "# native_stereo.txt `on`: the second render is in its first stretch; the next start reads\n"
           "# this (game/SyncStereo.h DecideGuard)\n"
           "tries=" + std::to_string(tries) + "\nstarted=" + started + "\n";
}

inline Guard ParseGuard(bool there, const std::string& text) {
    Guard g;
    g.there = there;
    if (!there) return g;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.rfind("tries=", 0) == 0) {
            g.tries = std::atoi(line.c_str() + 6);
        } else if (line.rfind("started=", 0) == 0) {
            g.started = line.substr(8);
        }
    }
    return g;
}

enum class GuardCall : uint8_t {
    Run,     // no guard: `on` as asked
    Stale,   // a guard from an older start than the last (flat starts came between, or an old
             // build's guard without its start): not counted, `on` as asked
    Closed,  // the last start closed normally (the player, the launcher, a WM_CLOSE): not counted
    Retry,   // the last start stopped in the guard (a crash, a hang, a forced close): once more
    Fail,    // kGuardMostTries starts in a row stopped in it: tell the player
};

inline const char* GuardCallName(GuardCall c) {
    switch (c) {
        case GuardCall::Run: return "no guard";
        case GuardCall::Stale: return "an older start's guard (not the last start's): not counted";
        case GuardCall::Closed: return "the last start closed normally: not counted";
        case GuardCall::Retry: return "the last start stopped in it: trying once more";
        case GuardCall::Fail: return "the second render stopped in its first stretch at the last starts";
    }
    return "?";
}

struct GuardInput {
    Guard guard;
    bool lastFound = false;      // tsushimavr_progress.txt had the last start
    std::string lastStarted;     // its started=
    bool lastExited = false;     // it closed normally
    bool lastCrashed = false;    // the crash handler ran in it
};

inline GuardCall DecideGuard(const GuardInput& in) {
    if (!in.guard.there) return GuardCall::Run;
    if (in.guard.started.empty() || !in.lastFound || in.guard.started != in.lastStarted) {
        return GuardCall::Stale;
    }
    if (in.lastExited && !in.lastCrashed) return GuardCall::Closed;
    return in.guard.tries >= kGuardMostTries ? GuardCall::Fail : GuardCall::Retry;
}

// The tries this start's guard writes: one more after a retry, else 1.
inline int NextTries(GuardCall c, int tries) {
    return c == GuardCall::Retry ? tries + 1 : 1;
}

// The headset's message, then the close: once it was in the headset kAlertMs, or after
// kAlertMs + kAlertGraceMs when the headset never shows it (no session yet, a menu's cover).
inline constexpr uint64_t kAlertMs = 8000;
inline constexpr uint64_t kAlertGraceMs = 12000;
inline constexpr uint64_t kCloseWaitMs = 20000;  // after WM_CLOSE, the process ends anyway

inline bool QuitDue(uint64_t shownMs, uint64_t waitedMs) {
    return shownMs >= kAlertMs || waitedMs >= kAlertMs + kAlertGraceMs;
}

// The words the player reads (the headset, the message box, the launcher).
inline std::string FailMessage(const std::string& why, bool fallback) {
    return fallback ? "Native stereo failed: " + why +
                          ". The eyes alternate (AER) for the rest of this run (native_stereo.txt "
                          "says `on fallback`). Start again to retry."
                    : "Native stereo failed: " + why +
                          ". The game will close. Start again to retry, or set Native stereo off "
                          "in the launcher.";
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

// --- Phase 2: the second render's calls ---------------------------------------------------------
// Each is a call the tick itself makes, at a fixed place in it, with the argument the tick gives
// it. Every one is checked in the tick's own bytes (the call's target, the `lea rcx` global, the
// `edx` value, the `rdx` context) and only the pinned build's values are accepted: on another
// build `on` stays off (the probe still works).

inline constexpr uint32_t kContext = 0x1A28AC0;  // the current context (rdx of some calls)

enum class Edx : uint8_t { None, Imm32, Zero, Dl };
enum StepFlag : uint8_t {
    kTimeMoves = 1,   // the tick runs it only while the clock's +0x28 (c[10]) is not 0
    kParticles = 2,   // the particle step: left out unless particles=1 (one simulation a pair)
    kAudio = 4,       // an audio call: never repeated
    kWorld3d = 8,     // the tick runs it only in a 3D world (the world's mode 2 and up)
    kLoadArg = 16,    // rcx = [global] (mov, not lea), and the call is skipped when it is 0
};

struct Step {
    const char* name;
    uint32_t call;    // the E8 (pinned)
    uint32_t target;  // what it calls (pinned)
    uint32_t argAt;   // the lea rcx (or mov rcx) before it, 0 = no argument
    uint32_t arg;     // its global (pinned)
    Edx edx;
    uint32_t edxAt;
    uint32_t edxValue;
    uint32_t ctxAt;   // a mov rdx, [context] before it, 0 = none
    uint8_t flags;
};

// Frame begin, as the tick calls it after the simulation.
inline constexpr Step kBeginStep = {"frame begin", 0x4C49B7, kFrameBegin, 0x4C49B0, kRenderFrame,
                                    Edx::Imm32, 0x4C49AB, 3, 0, 0};

// The block the tick runs between the simulation and the render half when no simulation step
// was taken this frame (bl = 0) and the clock's +0x28 is not 0 (+0x4C4CA0..+0x4C4D11).
inline constexpr Step kPrepSteps[] = {
    {"prep 1", 0x4C4CA7, 0x5A1610, 0x4C4CA0, kGameObject, Edx::None, 0, 0, 0, 0},
    {"prep 2 (audio)", 0x4C4CB3, 0x5B2E00, 0x4C4CAC, 0x20B6AD0, Edx::None, 0, 0, 0, kAudio},
    {"prep 3", 0x4C4CB8, 0x576250, 0, 0, Edx::None, 0, 0, 0, 0},
    {"prep 4", 0x4C4CBD, 0x717FC0, 0, 0, Edx::None, 0, 0, 0, 0},
    {"prep 5", 0x4C4CC9, 0x5A1610, 0x4C4CC2, kGameObject, Edx::None, 0, 0, 0, 0},
    {"prep 6", 0x4C4CD7, 0x59CA60, 0x4C4CD0, kGameObject, Edx::Zero, 0x4C4CCE, 0, 0, 0},
    {"prep 7", 0x4C4CE3, 0x7266D0, 0x4C4CDC, 0x3497D88, Edx::None, 0, 0, 0, 0},
    {"prep 8", 0x4C4CEF, 0x7265B0, 0x4C4CE8, 0x3497D88, Edx::None, 0, 0, 0, 0},
    {"prep 9", 0x4C4CFB, 0x5A1610, 0x4C4CF4, kGameObject, Edx::None, 0, 0, 0, 0},
    {"prep 10", 0x4C4D0C, 0x59E160, 0x4C4D05, kGameObject, Edx::Imm32, 0x4C4D00, 2, 0, 0},
};

// The render half (+0x4C4D11 to frame end). Left out, as the spec's list does: the profiler
// marker at +0x4C4DB1, the AA object's reset (+0x618E90, only when the frame counter moves on),
// the stack of AA scopes at +0x4C4EE0, and the empty +0x3A3F40.
inline constexpr Step kRenderSteps[] = {
    {"1", 0x4C4D18, 0x5A1610, 0x4C4D11, kGameObject, Edx::None, 0, 0, 0, 0},
    {"2", 0x4C4D24, 0x7C9E50, 0x4C4D1D, 0x17B4910, Edx::None, 0, 0, 0, 0},
    {"3", 0x4C4D30, 0x709850, 0x4C4D29, 0x3496160, Edx::None, 0, 0, 0, 0},
    {"4", 0x4C4D3C, 0x59CCA0, 0x4C4D35, kGameObject, Edx::None, 0, 0, 0, 0},
    {"5", 0x4C4D48, 0x53DEF0, 0x4C4D41, 0x149D848, Edx::None, 0, 0, 0, 0},
    {"6 store previous", 0x4C4D61, 0x59C870, 0x4C4D5A, kGameObject, Edx::None, 0, 0, 0,
     kTimeMoves},
    {"7", 0x4C4D6D, 0x5A1610, 0x4C4D66, kGameObject, Edx::None, 0, 0, 0, kTimeMoves},
    {"8", 0x4C4D7E, 0x59E160, 0x4C4D77, kGameObject, Edx::Imm32, 0x4C4D72, 4, 0, kTimeMoves},
    {"9", 0x4C4D8A, 0x59C500, 0x4C4D83, kGameObject, Edx::None, 0, 0, 0, kTimeMoves},
    {"10", 0x4C4D9B, 0x59E160, 0x4C4D94, kGameObject, Edx::Imm32, 0x4C4D8F, 8, 0, kTimeMoves},
    {"11", 0x4C4DAC, 0x59E160, 0x4C4DA5, kGameObject, Edx::Imm32, 0x4C4DA0, 0x10, 0, kTimeMoves},
    {"12", 0x4C4DD3, 0x722CD0, 0x4C4DCC, 0x3497D88, Edx::None, 0, 0, 0, 0},
    {"13", 0x4C4DDF, 0x61B270, 0x4C4DD8, 0x33A8590, Edx::None, 0, 0, 0, 0},
    {"14", 0x4C4DEB, 0x61B5A0, 0x4C4DE4, 0x33A85B0, Edx::None, 0, 0, 0, 0},
    {"15", 0x4C4DF7, 0x5A0DB0, 0x4C4DF0, kGameObject, Edx::None, 0, 0, 0, 0},
    {"16", 0x4C4E03, 0x4DB1A0, 0x4C4DFC, 0x149B168, Edx::None, 0, 0, 0, 0},
    {"17", 0x4C4E0F, 0x7AF550, 0x4C4E08, 0x34D0CB0, Edx::None, 0, 0, 0, 0},
    {"18", 0x4C4E14, 0x69D3A0, 0, 0, Edx::None, 0, 0, 0, 0},
    {"20 temporal", 0x4C4E2C, 0x59CCE0, 0x4C4E25, kGameObject, Edx::None, 0, 0, 0, 0},
    {"21", 0x4C4E38, 0x7734D0, 0x4C4E31, 0x349F490, Edx::None, 0, 0, 0, 0},
    {"22", 0x4C4E44, 0x79E4C0, 0x4C4E3D, 0x34CB9F0, Edx::None, 0, 0, 0, 0},
    {"23", 0x4C4E50, 0x65A800, 0x4C4E49, 0x14AD970, Edx::None, 0, 0, 0, 0},
    {"24", 0x4C4E5C, 0x65C0E0, 0x4C4E55, 0x14AD970, Edx::None, 0, 0, 0, 0},
    {"25", 0x4C4E68, 0x65EAC0, 0x4C4E61, 0x14ADF38, Edx::None, 0, 0, 0, 0},
    {"26", 0x4C4E74, 0x7B3B70, 0x4C4E6D, 0x34D0CB0, Edx::None, 0, 0, 0, 0},
    {"27", 0x4C4E80, 0x782460, 0x4C4E79, 0x14B2410, Edx::None, 0, 0, 0, 0},
    {"28", 0x4C4E8C, 0x637590, 0x4C4E85, 0x14ACE68, Edx::None, 0, 0, 0, 0},
    {"29", 0x4C4E98, 0x6318A0, 0x4C4E91, 0x33B09E0, Edx::None, 0, 0, 0, 0},
    {"30", 0x4C4EA4, 0x7CBC10, 0x4C4E9D, 0x17B4B10, Edx::None, 0, 0, 0, 0},
    {"31", 0x4C4EB0, 0x619930, 0x4C4EA9, 0x338AF90, Edx::None, 0, 0, 0, 0},
    {"32", 0x4C4ECE, 0x59E160, 0x4C4EC7, kGameObject, Edx::Imm32, 0x4C4EC2, 0x20, 0, kTimeMoves},
    {"33", 0x4C4EDC, 0x59F850, 0x4C4ED5, kGameObject, Edx::Dl, 0x4C4ED3, 1, 0, 0},
    {"35", 0x4C4F39, 0x632E00, 0x4C4F32, 0x33B09E0, Edx::None, 0, 0, 0x4C4F2B, 0},
    {"36 frame view", 0x4C4F45, 0x5A0950, 0x4C4F3E, kGameObject, Edx::None, 0, 0, 0, 0},
    {"37", 0x4C4F58, 0x666090, 0x4C4F51, 0x33C8DB0, Edx::None, 0, 0, 0x4C4F4A, 0},
    {"38 particles", 0x4C4F6B, 0x74E5F0, 0x4C4F64, 0x349C0D0, Edx::None, 0, 0, 0x4C4F5D,
     kParticles},
    {"39", 0x4C4F77, 0x5A1610, 0x4C4F70, kGameObject, Edx::None, 0, 0, 0, 0},
    {"40", 0x4C4F7C, 0x6B4E80, 0, 0, Edx::None, 0, 0, 0, 0},
    {"41", 0x4C4FA7, 0x665F90, 0x4C4FA0, 0x33C8DB0, Edx::None, 0, 0, 0x4C4F99, 0},
    {"42 renderables", 0x4C4FB3, 0x59FBC0, 0x4C4FAC, kGameObject, Edx::None, 0, 0, 0, 0},
    {"43", 0x4C4FBF, 0x748B40, 0x4C4FB8, 0x349C0D0, Edx::None, 0, 0, 0, 0},
    {"44", 0x4C4FE3, 0x6333B0, 0x4C4FD0, 0x33B09C0, Edx::None, 0, 0, 0x4C4FDC, kLoadArg},
    {"45", 0x4C4FEF, 0x643E80, 0x4C4FE8, 0x33B3080, Edx::None, 0, 0, 0, 0},
    {"46 jobs", 0x4C4FFB, 0x4DBAA0, 0x4C4FF4, 0x1A1F850, Edx::None, 0, 0, 0, 0},
    {"47", 0x4C5007, 0x59F410, 0x4C5000, kGameObject, Edx::None, 0, 0, 0, 0},
    {"48 view constants", 0x4C5013, 0x77F440, 0x4C500C, 0x34B73D0, Edx::None, 0, 0, 0, 0},
    {"49", 0x4C502B, 0x5A0EF0, 0x4C5024, kGameObject, Edx::None, 0, 0, 0, 0},
    {"50", 0x4C5037, 0x74D390, 0x4C5030, 0x349C0D0, Edx::None, 0, 0, 0, 0},
    {"51", 0x4C5043, 0x7B69A0, 0x4C503C, 0x34D0CB0, Edx::None, 0, 0, 0, 0},
    {"52", 0x4C504F, 0x7B4170, 0x4C5048, 0x34D0CB0, Edx::None, 0, 0, 0, 0},
    {"53", 0x4C505B, 0x580CB0, 0x4C5054, 0x1ED1450, Edx::None, 0, 0, 0, 0},
    {"54", 0x4C5070, 0x6578A0, 0, 0, Edx::None, 0, 0, 0, kWorld3d},
    {"55 frame end", 0x4C507C, kFrameEnd, 0x4C5075, kRenderFrame, Edx::None, 0, 0, 0, 0},
};

// The tick's tail after frame end, of which these three run between the eyes too (the
// allocator's and resources' calls do not).
inline constexpr Step kTailSteps[] = {
    {"tail 1", 0x4C508A, 0x59F850, 0x4C5083, kGameObject, Edx::Zero, 0x4C5081, 0, 0, 0},
    {"tail 2", 0x4C50EF, 0x605C30, 0, 0, Edx::None, 0, 0, 0, 0},
    {"tail 3", 0x4C5107, 0x7C7DF0, 0x4C5100, 0x34D5FA0, Edx::None, 0, 0, 0, 0},
};

// Checks one step in the tick's bytes. `why` says what was wrong.
template <typename Fetch>
bool CheckStep(const Step& s, Fetch&& fetch, const char** why) {
    const uint8_t* call = fetch(s.call, 5);
    if (!call || call[0] != 0xE8 || RelTarget(s.call, 1, 5, fetch) != s.target) {
        *why = "the call";
        return false;
    }
    if (s.argAt) {
        const uint8_t* a = fetch(s.argAt, 7);
        const uint8_t op = (s.flags & kLoadArg) ? 0x8B : 0x8D;
        if (!a || a[0] != 0x48 || a[1] != op || a[2] != 0x0D ||
            RelTarget(s.argAt, 3, 7, fetch) != s.arg) {
            *why = "the argument";
            return false;
        }
    }
    if (s.edx != Edx::None) {
        const uint8_t* e = fetch(s.edxAt, 5);
        bool ok = false;
        if (e && s.edx == Edx::Imm32) ok = e[0] == 0xBA && static_cast<uint32_t>(Int32At(e + 1)) == s.edxValue;
        if (e && s.edx == Edx::Zero) ok = e[0] == 0x33 && e[1] == 0xD2;
        if (e && s.edx == Edx::Dl) ok = e[0] == 0xB2 && e[1] == s.edxValue;
        if (!ok) {
            *why = "edx";
            return false;
        }
    }
    if (s.ctxAt) {
        const uint8_t* c = fetch(s.ctxAt, 7);
        if (!c || c[0] != 0x48 || c[1] != 0x8B || c[2] != 0x15 ||
            RelTarget(s.ctxAt, 3, 7, fetch) != kContext) {
            *why = "the context";
            return false;
        }
    }
    *why = "";
    return true;
}

// History stamps: each temporal pass keeps its history only when its stamp is the frame counter
// minus 1; the first render sets them to the counter. Each is checked where the game compares it.
struct Stamp {
    const char* name;
    uint32_t site;        // the compare (or the AA object's field compare)
    const char* pattern;
    uint32_t counterAt;   // the mov of the frame counter: rel32 at +2, 6 bytes; 0 = none
    uint32_t stampAt;     // the cmp [rip], eax: rel32 at +2, 6 bytes; 0 = a field of the AA object
    uint32_t stamp;       // the global (pinned), or the AA object's field
};
inline constexpr uint32_t kAaObject = 0x338AF90;  // the AA object (step 31's argument)
inline constexpr Stamp kStamps[] = {
    {"lighting", 0x63D336, "8B 05 ?? ?? ?? ?? FF C8 39 05 ?? ?? ?? ??", 0x63D336, 0x63D33E,
     0x14AD820},
    {"shadow mask", 0x65F6F8, "8B 05 ?? ?? ?? ?? F3 41 0F 59 C0 FF C8 39 05 ?? ?? ?? ??", 0x65F6F8,
     0x65F705, 0x33C8CEC},
    {"screen effect", 0xAF9876, "8B 05 ?? ?? ?? ?? 45 0F 57 C0 FF C8 39 05 ?? ?? ?? ??", 0xAF9876,
     0xAF9882, 0x3503698},
    {"AA +0x1C00C", 0x614B46, "8B 0D ?? ?? ?? ?? FF C9 39 8F 0C C0 01 00 75 ?? 39 8F 10 C0 01 00",
     0x614B46, 0, 0x1C00C},
    {"AA +0x1C010", 0x614B46, "8B 0D ?? ?? ?? ?? FF C9 39 8F 0C C0 01 00 75 ?? 39 8F 10 C0 01 00",
     0x614B46, 0, 0x1C010},
    {"AA +0x1C008", 0xAF7D2A, "8D 42 FF 39 81 08 C0 01 00", 0, 0, 0x1C008},
};

template <typename Fetch>
bool CheckStamp(const Stamp& s, Fetch&& fetch) {
    const size_t n = PatternSize(s.pattern);
    if (!n || !Matches(fetch(s.site, n), s.pattern)) return false;
    if (s.counterAt && RelTarget(s.counterAt, 2, 6, fetch) != kFrameCounter) return false;
    if (s.stampAt && RelTarget(s.stampAt, 2, 6, fetch) != s.stamp) return false;
    return true;
}

// What a stamp should be before the second render: the counter's value - 1 if the first render
// set it to the counter, else as it is.
inline uint32_t RewoundStamp(uint32_t stamp, uint32_t counter) {
    return stamp == counter ? counter - 1 : stamp;
}

// The job scheduler (step 46's argument): it waits until jobs done (+0x2B5C64) equals jobs
// made (+0x2B5C60). The second render starts only when they are equal already.
inline constexpr uint32_t kScheduler = 0x1A1F850;
inline constexpr uint32_t kJobsMade = 0x2B5C60;
inline constexpr uint32_t kJobsDone = 0x2B5C64;
inline constexpr Piece kSchedulerPiece = {0x4DBAAA,
                                          "8B 91 60 5C 2B 00 48 8B F9 8B 81 64 5C 2B 00 3B C2"};

// The scheduler's frame [static]. Jobs made counts the frame's command contexts (each opened by a
// `lock xadd` on +0x2B5C60, +0x4DA4AB), jobs done counts the ones closed (`lock inc` +0x4DA314).
// Frame end calls the scheduler's flip (+0x5779E8: +0x4D8850(scheduler)), which reads jobs made
// (+0x4D89E2), submits that many contexts and sets jobs made to 0 (+0x4D9AA3); jobs done is set
// to 0 only by frame begin's scheduler call (+0x4D7EB0, at +0x4D832A). So after frame end jobs
// made is 0 and jobs done is the frame's count: `made == done` (what step 46 waits for inside
// the frame) is never true there. The second render waits instead until jobs done reaches what
// the flip read (OnFlip hooks +0x4D89E2), and its own frame begin then starts a fresh count.
inline constexpr uint32_t kFlipCall = 0x5779E8;      // frame end: call flip(scheduler)
inline constexpr uint32_t kFlipArg = 0x5779E1;       // lea rcx, scheduler
inline constexpr uint32_t kFlip = 0x4D8850;
inline constexpr uint32_t kFlipRead = 0x4D89E2;      // mov r15d, [rdi + jobs made] (the hook)
inline constexpr Piece kFlipPieces[] = {
    {kFlipRead, "44 8B BF 60 5C 2B 00 44 89 7D 88"},
    {0x4D9A9D, "33 C0 49 89 4D 48 41 89 85 60 5C 2B 00"},  // jobs made = 0
    {0x4D832A, "C7 87 64 5C 2B 00 00 00 00 00"},            // frame begin: jobs done = 0
    {0x4DA314, "F0 FF 81 64 5C 2B 00"},                     // a context closed: jobs done + 1
};

// Where the first render's jobs are, read right after its frame end.
enum class Jobs : uint8_t {
    Done,     // every context the flip submitted is closed (and none opened since)
    Running,  // jobs done is still under what the flip read: wait (up to wait_ms)
    Open,     // jobs made is not 0: a context was opened after the flip
    NoFlip,   // no flip seen since the last frame end: the counters are not this frame's
};

inline Jobs JobsAfterFlip(bool flipped, uint32_t madeAtFlip, uint32_t made, uint32_t done) {
    if (!flipped) return Jobs::NoFlip;
    if (made != 0) return Jobs::Open;
    if (done < madeAtFlip) return Jobs::Running;
    return Jobs::Done;
}

inline const char* JobsName(Jobs j) {
    switch (j) {
        case Jobs::Done: return "done";
        case Jobs::Running: return "jobs still running";
        case Jobs::Open: return "a job opened after frame end";
        case Jobs::NoFlip: return "no scheduler flip seen";
    }
    return "?";
}

// Frame end's last call releases the grass's two per-frame buffers (+0x98, +0xB8 through the
// engine's retire +0x7E23A0). Between the eyes it would leave the second render without them,
// so the first render's frame end skips it (the hook sets rip past the call) and the second
// render's frame end makes it.
inline constexpr uint32_t kGrass = 0x34CB3A0;
inline constexpr uint32_t kGrassRelease = 0x79ACD0;
inline constexpr uint32_t kGrassSite = 0x577A54;   // lea rcx, grass; call release
inline constexpr uint32_t kGrassAfter = 0x577A60;  // where frame end goes on
inline constexpr uint32_t kFrameEndFrame = 0x28;   // frame end's return address at rsp + 0x28 there
inline constexpr Piece kGrassPieces[] = {
    {kGrassSite, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 5C 24 38"},
    {kGrassRelease, "40 53 48 83 EC 20 48 8B D9 48 81 C1 98 00 00 00 E8"},
};

// The shadow mask's frame (2026-12-09, the owner: "The shadows are flickering really bad. Soft
// shadows are flickering as well.") [static]. Frame view (step 36, +0x5A0950) calls +0x65F310
// once a tick (+0x5A0B53 mov rcx, [rsi+0x1EA08]; +0x5A0B5A call). It fits a box over the
// player's parts, aims from the camera (+0x550, each eye's own) at it and keeps two values
// smoothed over time: a scalar at +0x14ADF68 and the aim at +0x33C8CF0, eased toward the new
// ones by min(game dt x 8, 1) when its stamp (+0x33C8CEC) is the frame counter - 1. Then it
// writes a matrix (+0x33C8CA0 .. +0x33C8CDF, read at +0x9A72FE; the spec's "shadow mask") and the
// stamp. With game dt 0 (the second render's frozen clock) it skips the easing (`jbe`), so
// the right eye took the raw aim from its own position, 6 cm off, every tick, and the left eye
// eased only 16% from that: the two eyes' shadow frames differed each tick and the game's
// smoothing was gone. Now (`shadow_frame=left`, the default) the second render skips the call,
// so both eyes use the left eye's frame (one shadow for the world, as the game draws one) and
// the left eye's easing runs on unbroken; its stamp is then not rewound (the next tick's left
// eye must find the counter - 1 there). `shadow_frame=each` is the old way, for an A/B.
inline constexpr uint32_t kShadowFrameSite = 0x5A0B53;   // mov rcx, [rsi+0x1EA08]; call (hook)
inline constexpr uint32_t kShadowFrameAfter = 0x5A0B5F;  // where frame view goes on
inline constexpr uint32_t kShadowFrame = 0x65F310;
inline constexpr uint32_t kShadowFrameStamp = 0x33C8CEC;
inline constexpr Piece kShadowFramePieces[] = {
    {kShadowFrameSite, "48 8B 8E 08 EA 01 00 E8 ?? ?? ?? ?? 48 8D 0D"},
    {kShadowFrame, "48 8B C4 53 56 41 56 48 81 EC 60 01 00 00"},
};

template <typename Fetch>
bool CheckShadowFrame(Fetch&& fetch) {
    for (const Piece& g : kShadowFramePieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    return RelTarget(kShadowFrameSite + 7, 1, 5, fetch) == kShadowFrame;
}

// --- Skinning not ready (2026-12-11, skin_wait=; docs/NATIVE-STEREO.md B11) [static] ----------
// The bone job +0x59EC90 (handed out by +0x59F7A0, `lea rdx, [+0x59EC90]`) takes the list of
// skinned objects at [+0x1EF2340] (count, int32, at +0x1EF2348; the next index by `lock xadd`
// at +0x1EF2358), and for each one spins (`call +0x577CC0` with 0, a yield) until the object's
// byte +0x3B is not 0, then writes its bones relative to the main camera's +0x550. The spec
// says the second render is skipped while skinning is not ready; here every second render first
// counts the list's objects not ready, and with skin_wait=1 such a tick has no second render.
inline constexpr uint32_t kSkinJob = 0x59EC90;
inline constexpr uint32_t kSkinListLoad = 0x59ECA6;   // mov rsi, [+0x1EF2340]
inline constexpr uint32_t kSkinCountLoad = 0x59ECAD;  // mov edi, [+0x1EF2348]
inline constexpr uint32_t kSkinWaitLoop = 0x59ED22;   // mov rbx, [rsi+rax*8]; movzx eax, [rbx+0x3B]
inline constexpr uint32_t kSkinList = 0x1EF2340;
inline constexpr uint32_t kSkinCount = 0x1EF2348;
inline constexpr uint32_t kSkinReadyAt = 0x3B;
inline constexpr int kSkinMost = 8192;                // a larger count is not read
inline constexpr Piece kSkinPieces[] = {
    {kSkinListLoad, "48 8B 35 ?? ?? ?? ?? 8B 3D ?? ?? ?? ?? 41 0F 29 73 E8"},
    {kSkinWaitLoop, "48 8B 1C C6 0F B6 43 3B 84 C0 75 ?? 66 90 33 C9 E8"},
};

template <typename Fetch>
bool CheckSkinList(Fetch&& fetch) {
    for (const Piece& g : kSkinPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    return RelTarget(kSkinListLoad, 3, 7, fetch) == kSkinList &&
           RelTarget(kSkinCountLoad, 2, 6, fetch) == kSkinCount;
}

enum class Skin : uint8_t { Ready, NotReady, Unread };

// The list's objects not ready. readPtr(address, &value) and readByte(address, &value) read
// the game's memory (false: not readable). A count outside 0..kSkinMost, a null entry or an
// unreadable one: Unread (nothing is decided by it).
template <typename ReadPtr, typename ReadByte>
Skin SkinState(int32_t count, uintptr_t list, ReadPtr&& readPtr, ReadByte&& readByte,
               int* notReady) {
    *notReady = 0;
    if (count < 0 || count > kSkinMost) return Skin::Unread;
    if (count == 0) return Skin::Ready;
    if (!list) return Skin::Unread;
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t object = 0;
        uint8_t ready = 0;
        if (!readPtr(list + static_cast<uintptr_t>(i) * 8, &object) || !object ||
            !readByte(object + kSkinReadyAt, &ready)) {
            return Skin::Unread;
        }
        if (ready == 0) ++*notReady;
    }
    return *notReady ? Skin::NotReady : Skin::Ready;
}

// Whether the second render runs for this skinning state (skin_wait=1 skips NotReady only).
inline bool SkinAllows(Skin s, bool skinWait) {
    return !(skinWait && s == Skin::NotReady);
}

// --- The left eye's GPU work (2026-12-11, gpu_wait=) -------------------------------------------
// The spec's simplest fix for the CPU-written buffers both renders share (the AA object's
// instance streams, the shadow/light buffers): before the second render, a fence signalled on
// the game's present queue, and waited for. At most this long; a wait that runs out lets the
// second render go on (counted: the race is then as before).
inline constexpr uint32_t kGpuWaitMostMs = 25;

// Whether a stamp is rewound before the second render: all of them, except the shadow mask's
// when the second render skips the shadow frame (nothing there reads it then).
inline bool RewindsStamp(const Stamp& s, bool skipShadowFrame) {
    return !(skipShadowFrame && s.stampAt && s.stamp == kShadowFrameStamp);
}

// --- The sun's cascades (2026-12-09 evening, docs/NATIVE-STEREO.md B10) ------------------------
// The owner, in the headset with `on`: the sun's shadows, the dappled shadows of leaves most,
// still flicker with shadow_frame=left; native stereo switched off live (the eyes alternate),
// they were steady. Every graphics setting (AA, SMAA, bloom) made no difference.
//
// [static] Frame view (step 36, +0x5A0950) calls +0x5A06A0 at +0x5A0B20. It fits the cascades
// of the four shadow views from the main camera, +0x653E50(view, camera) at +0x5A0734..+0x5A0761
// for +0x33B2E80 (the sun: type 0 at +0x1C0, its light from +0x33C8BA0, the CSM distances),
// +0x33C8370, +0x33B2C50 and +0x33C8580. A view keeps its cascades at [view+0x18], 0x100 bytes
// each, [view+0x20] of them; a cascade's own camera is at +0xE0 (the fit, +0x648B00: a box
// around the main camera's frustum slice in the light's space, its centre snapped to the map's
// texels), its draw object at +0xE8, its view at +0xA0. Then each registered cascade is put on
// the tick's list of views to draw (+0x5A07C0) when +0x64CB50 says so (its camera's +0x19B4,
// which the fit sets). The sun's maps are two textures, +0x33B32E8 (even cascades) and
// +0x33B3910 (odd), not one per frame parity.
//
// The second render runs all of it again: the fit from the camera as the second render has it,
// and every sun map drawn again into the very textures the left eye's lighting sampled. If
// anything there differs (the fit, a cascade's draw list, the casters' wind, a pass the GPU
// overlaps), the eyes see different leaf shadows, every tick.
//
// cascades=left (the default): at +0x5A0766, after the four fits and before anything reads
// them, the second render's cascades are compared with the left render's and put back to them,
// so both eyes look up one fit. The 10 s line says how often, and by how much, the right eye's
// own fit differed (the evidence for the next step).
// shadow_maps=left: at +0x5A07D0 (where +0x64CB50's answer is tested) the sun view's cascades
// are left off the second render's list: the sun's maps are not drawn again, and the right eye
// samples the maps the left eye drew a moment before.
inline constexpr uint32_t kCascadeFit = 0x653E50;           // (view, camera)
inline constexpr uint32_t kFitCalls = 0x5A072A;             // 4 x (mov rdx, rbp; lea rcx; call)
inline constexpr uint32_t kCascadeFitDone = 0x5A0766;       // lea rcx, manager (hook)
inline constexpr uint32_t kShadowManager = 0x33B3080;
inline constexpr uint32_t kShadowManagerUpdate = 0x641D20;
inline constexpr uint32_t kCascadeListLoop = 0x5A07C0;      // mov rbp, [r13 + r14*8 + 0x118]
inline constexpr uint32_t kCascadeSubmit = 0x5A07D0;        // test al, al (hook; rbp = cascade)
inline constexpr uint32_t kCascadeWanted = 0x64CB50;
inline constexpr uint32_t kSunView = 0x33B2E80;
// fix/ns-hang-jobs (2026-12-14) [static + minidump]: leaving a cascade off the list (above) is
// not enough. The list only prepares its draw object [cascade+0xE8] (the per-draw table at
// +0x13B0); the cascade is drawn by another path that tests only the object's byte +0x18, still
// set by the left render: +0x644EF8 (and +0x6452D5) call +0x641210(cascade), which opens a
// context (+0x4DA5E0) with the callback +0x652A00, whose jobs (+0x647B70 -> +0x647950 ->
// +0x9B6030) read the table. Unprepared, it is null: the jobs faulted at +0x9B60DA
// (mov rcx, [r8 + rcx + 8], rcx = 0) on two JobWorker threads, their contexts never closed and
// step 46 waited forever (jobs made 35, done 7 in the dump; the owner's hang, 2026-12-14
// 10:17:16, the first pair after shadow_maps=left was added live). So a cascade left off the
// list in the second render is not drawn either: at +0x641210's entry (rcx = the cascade) the
// hook returns at once (rip = its own ret, nothing pushed yet), as the game's own callers do
// for a cascade with no draw object.
// fix/ns-shadowmaps-2 (2026-12-14 11:38) [minidump + static]: with the draw skipped too, the
// first pair after shadow_maps=left FAULTED in the second render's frame end (call 55, caught by
// RunCalls; its address was not kept then). That fault left frame end before its flip reset the
// render frame's one-slot job batch (+0x1CF4DD8, reset by +0x502B80 from the flip at +0x4D9A27).
// The next tick's frame begin (+0x577A80 -> +0x4F8130) appended the resource cache's sweep job
// (+0x504F60) to it a second time: the second entry (+0x1CF4E18) lies over the cache itself
// (+0x1CF4E20), zeroing its first list's pointer (count 35 left), and the batch ran two sweeps
// at once. One faulted at +0x504B90 (mov r14, [rbx], rbx = that null pointer) holding the cache's
// lock (+0x1CF4F60, owner 0x96C0), the other and the game's thread waited on it. So the worker
// crash is the frame end's fault's echo; the frame end read per-cascade state that a cascade left
// off the list never has prepared in this render (a second consumer after +0x641210's jobs).
// Leaving cascades out of the second render is therefore not safe: every consumer of their
// per-render state would have to be found. Until a design that keeps the game's own path (a
// throwaway target) exists, shadow_maps=left and shadow_all=1 are refused (logged) and the
// cascades are drawn again (shadow_maps=each). The fits are already one (cascades=left: 0 of
// thousands differed in the 10 s lines), so this costs the second render's shadow passes only.
inline constexpr bool kLeaveCascadesOutSafe = false;
// Whether a request to leave the second render's cascades out (shadow_maps=left, shadow_all=1)
// takes effect.
inline bool LeavesCascadesOut(bool asked) { return asked && kLeaveCascadesOutSafe; }
inline constexpr uint32_t kCascadeDraw = 0x641210;     // (cascade, ...): opens its draw (hook)
inline constexpr uint32_t kCascadeDrawRet = 0x6413A0;  // its ret
inline constexpr uint32_t kCascadeDrawCallers[] = {0x644F6A, 0x645612, 0x645751, 0x645873};
inline constexpr uint32_t kShadowViews[] = {0x33B2E80, 0x33C8370, 0x33B2C50, 0x33C8580};
inline constexpr int kShadowViewCount = static_cast<int>(std::size(kShadowViews));
inline constexpr Piece kCascadePieces[] = {
    {kFitCalls,
     "48 8B D5 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B D5 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? "
     "48 8B D5 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B D5 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? "
     "48 8D 0D ?? ?? ?? ?? E8"},
    {kCascadeListLoop, "4B 8B AC F5 18 01 00 00 48 8B CD E8 ?? ?? ?? ?? 84 C0 0F 84"},
    {kCascadeWanted,
     "48 83 B9 E8 00 00 00 00 75 03 32 C0 C3 48 8B 81 E0 00 00 00 0F B6 80 B4 19 00 00 C3"},
    {kCascadeFit, "40 55 53 56 41 55 41 57 48 8D AC 24 90 FE FF FF"},
    // fix/ns-hang-jobs: the cascade's draw, its entry and its ret.
    {kCascadeDraw, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 40"},
    {kCascadeDrawRet - 6, "48 83 C4 40 41 5E C3"},
};

template <typename Fetch>
bool CheckCascades(Fetch&& fetch) {
    for (const Piece& g : kCascadePieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    for (int i = 0; i < kShadowViewCount; ++i) {
        const uint32_t at = kFitCalls + static_cast<uint32_t>(i) * 15;
        if (RelTarget(at + 3, 3, 7, fetch) != kShadowViews[i] ||
            RelTarget(at + 10, 1, 5, fetch) != kCascadeFit) {
            return false;
        }
    }
    for (const uint32_t at : kCascadeDrawCallers) {  // fix/ns-hang-jobs: its callers
        if (RelTarget(at, 1, 5, fetch) != kCascadeDraw) return false;
    }
    return RelTarget(kCascadeFitDone, 3, 7, fetch) == kShadowManager &&
           RelTarget(kCascadeFitDone + 7, 1, 5, fetch) == kShadowManagerUpdate &&
           RelTarget(kCascadeListLoop + 11, 1, 5, fetch) == kCascadeWanted;
}

// The layout the fit uses [static: +0x653E50, +0x64AFB0, +0x64CB50].
inline constexpr uint32_t kViewCascades = 0x18;      // pointer to the cascades
inline constexpr uint32_t kViewCascadeCount = 0x20;  // int
inline constexpr uint32_t kCascadeStride = 0x100;
inline constexpr uint32_t kCascadeView = 0xA0;       // the view it belongs to
inline constexpr uint32_t kCascadeCamera = 0xE0;     // its camera (the fit)
inline constexpr int kMostCascades = 8;

// What a cascade's fit leaves, all floats: in the cascade, the light's matrix and its range
// (+0x10..+0x57) and its distances (+0x70..+0x8F); in its camera, the camera's matrices, origin,
// planes and frustum (+0x100..+0x69F, the same fields as the main camera's) and the box the
// shadow's constants read (+0x920..+0x97F, +0x6463A0 and +0x64AFB0). No pointers.
struct Span {
    uint32_t at;
    uint32_t size;
};
inline constexpr Span kCascadeSpans[] = {{0x10, 0x48}, {0x70, 0x20}};
inline constexpr Span kCascadeCameraSpans[] = {{0x100, 0x5A0}, {0x660, 0x40}, {0x920, 0x60}};

template <size_t N>
constexpr size_t SpansBytes(const Span (&spans)[N]) {
    size_t n = 0;
    for (const Span& s : spans) n += s.size;
    return n;
}
inline constexpr size_t kCascadeBytes = SpansBytes(kCascadeSpans);
inline constexpr size_t kCascadeCameraBytes = SpansBytes(kCascadeCameraSpans);
inline constexpr size_t kCascadeShotBytes = kCascadeBytes + kCascadeCameraBytes;

// One render's cascades, as its fit left them.
struct CascadeShot {
    bool valid = false;
    uint32_t counter = 0;                       // the frame counter it was taken in
    int count[kShadowViewCount] = {};           // cascades per view; -1: not read
    uintptr_t entry[kShadowViewCount][kMostCascades] = {};
    uintptr_t camera[kShadowViewCount][kMostCascades] = {};  // 0: none
    uint8_t bytes[kShadowViewCount][kMostCascades][kCascadeShotBytes] = {};
};

// `read(address, out, size)` -> bool. A view whose cascades cannot all be read is -1.
template <typename Read>
void TakeCascades(uintptr_t base, uint32_t counter, Read&& read, CascadeShot* s) {
    s->valid = true;
    s->counter = counter;
    for (int v = 0; v < kShadowViewCount; ++v) {
        s->count[v] = -1;
        const uintptr_t view = base + kShadowViews[v];
        uintptr_t list = 0;
        int32_t count = 0;
        if (!read(view + kViewCascades, &list, sizeof(list)) ||
            !read(view + kViewCascadeCount, &count, sizeof(count)) || count < 0 ||
            count > kMostCascades || (count > 0 && list == 0)) {
            continue;
        }
        bool ok = true;
        for (int c = 0; c < count && ok; ++c) {
            const uintptr_t entry = list + static_cast<uintptr_t>(c) * kCascadeStride;
            uintptr_t camera = 0;
            ok = read(entry + kCascadeCamera, &camera, sizeof(camera));
            s->entry[v][c] = entry;
            s->camera[v][c] = camera;
            uint8_t* out = s->bytes[v][c];
            for (const Span& sp : kCascadeSpans) {
                ok = ok && read(entry + sp.at, out, sp.size);
                out += sp.size;
            }
            for (const Span& sp : kCascadeCameraSpans) {
                if (camera) {
                    ok = ok && read(camera + sp.at, out, sp.size);
                } else {
                    std::memset(out, 0, sp.size);
                }
                out += sp.size;
            }
        }
        if (ok) s->count[v] = count;
    }
}

// How far apart two floats are: bit-equal is 0 (a NaN too); a NaN against anything else, or
// an infinity against a number, is infinite.
inline float FloatGap(float a, float b) {
    uint32_t ia = 0, ib = 0;
    std::memcpy(&ia, &a, sizeof(ia));
    std::memcpy(&ib, &b, sizeof(ib));
    if (ia == ib) return 0.0f;
    if (std::isnan(a) || std::isnan(b) || std::isinf(a) || std::isinf(b)) return INFINITY;
    return std::fabs(a - b);
}

// Whether a view's cascades are the same objects in both shots (so one can be put back over
// the other).
inline bool SameCascades(const CascadeShot& a, const CascadeShot& b, int v) {
    if (a.count[v] < 0 || a.count[v] != b.count[v]) return false;
    for (int c = 0; c < a.count[v]; ++c) {
        if (a.entry[v][c] != b.entry[v][c] || a.camera[v][c] != b.camera[v][c]) return false;
    }
    return true;
}

struct CascadeDiff {
    int compared = 0;    // cascades in views that are the same objects in both
    int differing = 0;   // of them, the ones whose fit differs
    int unmatched = 0;   // views read in one shot that are not the same in the other
    float worst = 0.0f;  // the largest gap of one float
    int view = -1;       // where it is
    int cascade = -1;
    uint32_t offset = 0;  // in the cascade, or in its camera
    bool inCamera = false;
};

// Where byte `i` of a cascade's shot is: in the cascade (false) or its camera (true), at `*at`.
inline bool ShotOffset(size_t i, uint32_t* at) {
    size_t from = 0;
    for (const Span& sp : kCascadeSpans) {
        if (i < from + sp.size) {
            *at = sp.at + static_cast<uint32_t>(i - from);
            return false;
        }
        from += sp.size;
    }
    for (const Span& sp : kCascadeCameraSpans) {
        if (i < from + sp.size) {
            *at = sp.at + static_cast<uint32_t>(i - from);
            return true;
        }
        from += sp.size;
    }
    *at = 0;
    return true;
}

inline CascadeDiff CompareCascades(const CascadeShot& left, const CascadeShot& right) {
    CascadeDiff d;
    for (int v = 0; v < kShadowViewCount; ++v) {
        if (!SameCascades(left, right, v)) {
            if (left.count[v] > 0 || right.count[v] > 0) ++d.unmatched;
            continue;
        }
        for (int c = 0; c < left.count[v]; ++c) {
            ++d.compared;
            bool differs = false;
            for (size_t i = 0; i + sizeof(float) <= kCascadeShotBytes; i += sizeof(float)) {
                float a = 0.0f, b = 0.0f;
                std::memcpy(&a, left.bytes[v][c] + i, sizeof(a));
                std::memcpy(&b, right.bytes[v][c] + i, sizeof(b));
                const float gap = FloatGap(a, b);
                if (gap == 0.0f) continue;
                differs = true;
                if (gap > d.worst || d.view < 0) {
                    d.worst = std::fmax(d.worst, gap);
                    d.view = v;
                    d.cascade = c;
                    d.inCamera = ShotOffset(i, &d.offset);
                }
            }
            if (differs) ++d.differing;
        }
    }
    return d;
}

// Puts `left`'s cascades back where `now` (the second render's) has the same objects. `write(
// address, in, size)` -> bool. Returns the cascades written.
template <typename Write>
int RestoreCascades(const CascadeShot& left, const CascadeShot& now, Write&& write) {
    int written = 0;
    for (int v = 0; v < kShadowViewCount; ++v) {
        if (!SameCascades(left, now, v)) continue;
        for (int c = 0; c < left.count[v]; ++c) {
            if (std::memcmp(left.bytes[v][c], now.bytes[v][c], kCascadeShotBytes) == 0) continue;
            const uint8_t* in = left.bytes[v][c];
            bool ok = true;
            for (const Span& sp : kCascadeSpans) {
                ok = write(left.entry[v][c] + sp.at, in, sp.size) && ok;
                in += sp.size;
            }
            for (const Span& sp : kCascadeCameraSpans) {
                if (left.camera[v][c]) ok = write(left.camera[v][c] + sp.at, in, sp.size) && ok;
                in += sp.size;
            }
            if (ok) ++written;
        }
    }
    return written;
}

// shadow_maps=left: a cascade of the sun's view is not drawn again by the second render.
inline bool KeepsLeftMap(uintptr_t base, uintptr_t cascadeView) {
    return cascadeView != 0 && cascadeView == base + kSunView;
}

// fix/ns-hang-jobs: the cascades this second render left off the list (kCascadeSubmit), whose
// draw (kCascadeDraw) it then skips. A render has at most a few dozen; more than kMost are
// drawn (and counted as not kept), never skipped without being left off.
struct KeptCascades {
    static constexpr int kMost = 64;
    uintptr_t at[kMost] = {};
    int count = 0;
    void Clear() { count = 0; }
    bool Add(uintptr_t cascade) {
        if (Has(cascade)) return true;
        if (cascade == 0 || count >= kMost) return false;
        at[count++] = cascade;
        return true;
    }
    bool Has(uintptr_t cascade) const {
        for (int i = 0; i < count; ++i) {
            if (at[i] == cascade) return true;
        }
        return false;
    }
};

// The clock's floats the second render freezes (as the frozen tick does), by index of 4 bytes
// in +0x149EDF0 (Clock_Update +0x56EE80): [0] real dt, [2] game dt, [6], [10] = [12] x [0]
// (the tick's "time moves" test), [14], [18] = [20] x [0] (the particles' step).
inline constexpr int kClockFloats = 22;
inline void FreezeClock(float c[kClockFloats]) {
    constexpr float kTiny = 1.0e-4f;
    c[0] = kTiny;
    c[2] = 0.0f;
    c[6] = 0.0f;
    c[10] = c[12] * kTiny;
    c[14] = 0.0f;
    c[18] = c[20] * kTiny;
}
inline constexpr int kFrozenIndices[] = {0, 2, 6, 10, 14, 18};

// Everything the second render needs, checked.
struct Plan {
    bool ok = false;
    const char* failed = "";   // the first step or check that was not as written
    const char* why = "";
    int steps = 0;              // checked steps
};

template <typename Fetch>
Plan CheckPlan(const Found& found, Fetch&& fetch) {
    Plan p;
    const auto fail = [&p](const char* what, const char* why) {
        p.ok = false;
        p.failed = what;
        p.why = why;
        return p;
    };
    if (!found.AllOk()) return fail("the places", "not all found");
    if (found.at[kTGameTick] != kGameTick || found.at[kTFrameEnd] != kFrameEnd ||
        found.at[kTFrameBegin] != kFrameBegin) {
        return fail("the tick", "not at its pinned place (another build)");
    }
    const char* why = "";
    if (!CheckStep(kBeginStep, fetch, &why)) return fail(kBeginStep.name, why);
    ++p.steps;
    for (const Step& s : kPrepSteps) {
        if (!CheckStep(s, fetch, &why)) return fail(s.name, why);
        ++p.steps;
    }
    for (const Step& s : kRenderSteps) {
        if (!CheckStep(s, fetch, &why)) return fail(s.name, why);
        ++p.steps;
    }
    for (const Step& s : kTailSteps) {
        if (!CheckStep(s, fetch, &why)) return fail(s.name, why);
        ++p.steps;
    }
    for (const Stamp& s : kStamps) {
        if (!CheckStamp(s, fetch)) return fail(s.name, "its compare");
    }
    if (!Matches(fetch(kSchedulerPiece.delta, PatternSize(kSchedulerPiece.pattern)),
                 kSchedulerPiece.pattern)) {
        return fail("the scheduler", "its counters");
    }
    for (const Piece& g : kFlipPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) {
            return fail("the scheduler's flip", "its bytes");
        }
    }
    if (RelTarget(kFlipArg, 3, 7, fetch) != kScheduler ||
        RelTarget(kFlipCall, 1, 5, fetch) != kFlip) {
        return fail("the scheduler's flip", "frame end's call");
    }
    for (const Piece& g : kGrassPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) {
            return fail("the grass release", "its bytes");
        }
    }
    if (RelTarget(kGrassSite, 3, 7, fetch) != kGrass ||
        RelTarget(kGrassSite + 7, 1, 5, fetch) != kGrassRelease) {
        return fail("the grass release", "its call");
    }
    p.ok = true;
    return p;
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

// --- The exe's own bytes ------------------------------------------------------------------------
// The places are checked in the exe file's .text, not in memory: the mod's other hooks (the
// camera's RebuildProjection hook, CameraProbe.cpp) change the first bytes of functions in
// memory, and the check would refuse them (2026-12-06..08: "RebuildProjection NOT found", so
// `on` only probed). The file is what the code is; the calls go to the functions' entries in
// memory, hooks and all, as the game's own calls do.

struct FileText {
    const uint8_t* data = nullptr;  // the .text section's raw bytes in the file
    size_t size = 0;                // the smaller of its raw and virtual sizes
    uint32_t rva = 0;               // its RVA
    uint32_t virtualSize = 0;
};

// The .text section of a PE file read as it is on disk; false if it is not one.
inline bool TextOfFile(const uint8_t* file, size_t size, FileText* out) {
    const auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, file + o, 2); return v; };
    const auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, file + o, 4); return v; };
    if (!file || size < 0x400 || file[0] != 'M' || file[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > size || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + static_cast<size_t>(i) * 40;
        if (s + 40 > size) return false;
        if (std::memcmp(file + s, ".text\0\0\0", 8) == 0) {
            const uint32_t virt = u32(s + 8), rva = u32(s + 12), raw = u32(s + 16), at = u32(s + 20);
            const size_t n = virt < raw ? virt : raw;
            if (static_cast<size_t>(at) + n > size) return false;
            *out = FileText{file + at, n, rva, virt};
            return true;
        }
    }
    return false;
}

// The bytes of `t` at an RVA, or nullptr outside it.
inline const uint8_t* FetchText(const FileText& t, uint32_t rva, size_t size) {
    if (!t.data || rva < t.rva || static_cast<uint64_t>(rva) + size > static_cast<uint64_t>(t.rva) + t.size) {
        return nullptr;
    }
    return t.data + (rva - t.rva);
}

// --- Health: when `on` falls back to the alternating eyes (AER) ----------------------------------
// Counted by the frame end's hook over a window of the game's ticks in a 3D world with the
// second render wanted. Any of these, twice in a row, turns the second render off for the run
// and the camera back to alternating eyes (stereo_on.txt's pairs), so the headset keeps depth.

struct HealthWindow {
    uint64_t ticks = 0;        // ticks that wanted a second render: a 3D world, and with the
                               // eyes, a first render that was the left eye of a pair
    uint64_t ran = 0;          // second renders that ran
    uint64_t busy = 0;         // ticks skipped: the jobs were still running after the wait
    uint64_t presents = 0;     // the game's presents over the same ticks
    uint64_t headsetFrames = 0;  // headset frames that showed a game image from the head
    uint64_t headsetPairs = 0;   // of those, frames that showed a matched pair
};

enum class Verdict : uint8_t {
    Wait,            // too few ticks to say
    Good,
    Busy,            // under half the ticks had their second render: the jobs never finish
    NoPresent,       // the second render did not make a present of its own
    ExtraPresents,   // more presents than renders: the eyes cannot be told apart
    NoPairs,         // the headset did not get the pairs
};

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Wait: return "too few ticks yet";
        case Verdict::Good: return "good";
        case Verdict::Busy:
            return "the second render was skipped in over half the ticks (jobs still running)";
        case Verdict::NoPresent: return "the second render made no present of its own";
        case Verdict::ExtraPresents:
            return "more presents than renders (the eyes cannot be told apart)";
        case Verdict::NoPairs: return "the headset did not show the pairs";
    }
    return "?";
}

inline constexpr uint64_t kHealthTicks = 120;  // the least a window judges (2 s at 60 ticks/s)

// Each tick presents once for its first render and once for each second render that ran.
inline Verdict Judge(const HealthWindow& w, bool eyes) {
    if (w.ticks < kHealthTicks) return Verdict::Wait;
    if (w.ran * 2 < w.ticks) return Verdict::Busy;
    const uint64_t expected = w.ticks + w.ran;
    if (w.presents * 2 < w.ticks * 2 + w.ran) return Verdict::NoPresent;  // under ticks + ran/2
    if (w.presents * 4 > expected * 5) return Verdict::ExtraPresents;     // over 1.25 x
    if (eyes && w.ran >= kHealthTicks && w.headsetFrames >= kHealthTicks &&
        w.headsetPairs * 2 < w.headsetFrames) {
        return Verdict::NoPairs;
    }
    return Verdict::Good;
}

// Two bad windows in a row: fall back. Returns true when this verdict makes it so.
struct HealthJudge {
    Verdict last = Verdict::Wait;
    int bad = 0;
    bool Add(Verdict v) {
        if (v == Verdict::Wait) return false;
        last = v;
        bad = v == Verdict::Good ? 0 : bad + 1;
        return bad >= 2;
    }
};

// After two bad windows in a row the second render pauses (the eyes alternate, AER) and then
// tries again, each pause twice as long as the last (10 s, 20 s, 40 s, 80 s, then 160 s). Skipped
// ticks (busy) may pass, so they retry for the whole run; the other verdicts say the renders are
// wrong, not late, and give up for the run after kMostPauses pauses. A good window starts the
// pauses over. A fault never retries (FallBack).
inline constexpr uint64_t kFirstPauseMs = 10000;
inline constexpr int kLongestPauseStep = 4;  // 10 s << 4 = 160 s
inline constexpr int kMostPauses = 3;

struct Backoff {
    int pauses = 0;          // pauses since the last good window
    uint64_t until = 0;      // paused until this time (ms), 0 = running
    // A fall (two bad windows in a row) at `now`: the pause in ms, or 0 = off for the run.
    uint64_t Fall(Verdict v, uint64_t now) {
        if (v != Verdict::Busy && pauses >= kMostPauses) {
            until = 0;
            return 0;
        }
        const int step = pauses < kLongestPauseStep ? pauses : kLongestPauseStep;
        const uint64_t ms = kFirstPauseMs << step;
        ++pauses;
        until = now + ms;
        return ms;
    }
    bool Paused(uint64_t now) const { return until != 0 && now < until; }
    // True once, when a pause has run out at `now`.
    bool Resume(uint64_t now) {
        if (until == 0 || now < until) return false;
        until = 0;
        return true;
    }
    void Good() { pauses = 0; }
};

// --- The eyes of the camera's poses ----------------------------------------------------------
// The camera hook (CameraProbe.cpp) gives each pose of the main view an eye. Alternating eyes
// (stereo_on.txt, and `on`'s fail-safe): the left eye starts a pair and the next pose is its
// right eye, unless more than kPairGapMs passed (a new pair then). Native stereo with the eyes
// (`on`, eyes=1, PairsPerTick): every pose is a pair's left eye, its right eye drawn by the same
// tick's second render; nothing carries over from one tick to the next, so a pose that is not
// followed by a second render (a skipped tick) cannot make the next one a right eye.

inline constexpr uint64_t kPairGapMs = 50;

struct PairEyes {
    uint64_t pair = 0;   // the pair number of the last pose (1 the first)
    int next = 0;        // the eye of the next pose (alternating eyes)
    uint64_t tick = 0;   // the last pose's time (ms)
    // One pose at `now`: its eye (0 left, 1 right); *fresh when it starts a pair.
    int Step(bool tickPairs, uint64_t now, bool* fresh) {
        if (tickPairs) next = 0;
        *fresh = next == 0 || now - tick > kPairGapMs;
        if (*fresh) {
            next = 0;
            ++pair;
        }
        tick = now;
        const int eye = next;
        // Native pairs: the right eye is the second render's, so the next pose starts a pair
        // even when the eyes go back to alternating (a pause, the fall-back).
        next = tickPairs ? 0 : eye ^ 1;
        return eye;
    }
    // The next pose starts a pair (a recentre, a pose that makes no pair).
    void Reset() { next = 0; }
};

// Whether a first render left a right eye for its tick's second render to draw.
inline bool SecondEyeFor(bool vr, uint64_t pair, int eye, bool pairsPerTick) {
    return vr && pair != 0 && eye == 0 && pairsPerTick;
}

// --- Ticks without a pair, with the game's temporal AA -------------------------------------------
// Why a 3D tick under `on` with the eyes had no pair (the frame end's hook). The game's temporal
// AA or upscaler keeps one history for both eyes: with eyes that alternate through it, it blends
// them (a doubled picture); so whenever ticks pass without pairs while it is temporal, the log
// warns once per kNoPairWarnMs.
enum class NoPair : uint8_t {
    None,       // the pair ran
    NotPosed,   // the camera hook did not pose the main view this tick (a menu, the pause
                // screen, a cutscene): the game's own camera, one image
    NotLeft,    // posed, but not as a pair's left eye (no head, no IPD yet)
    Skipped,    // the second render was skipped (jobs still running, no clock): the last pair
                // is repeated
    Paused,     // the second render paused (Backoff): the eyes alternate (AER)
    Off,        // fell back for the run (a fault, the health, the crash guard): AER
};

inline const char* NoPairName(NoPair why) {
    switch (why) {
        case NoPair::None: return "a pair";
        case NoPair::NotPosed: return "the camera not posed (a menu, the pause screen or a cutscene)";
        case NoPair::NotLeft: return "posed, but not a pair's left eye";
        case NoPair::Skipped: return "the second render skipped";
        case NoPair::Paused: return "the second render paused (the eyes alternate)";
        case NoPair::Off: return "the second render off for the run (the eyes alternate)";
    }
    return "?";
}

// ns-pairs-drop: NoPair::NotPosed split into its real causes, for the 10 s line. The camera hook
// (CameraProbe.cpp OnSetPose) counts each main-view SetPose it leaves unposed, by why; at the
// frame end the counts that moved since the last frame end say why this tick was not posed. None
// moved: the game made no SetPose of the main view at all (the VR menu's pause, a load).
enum class Unposed : uint8_t {
    GameMenu,    // the game's menu camera (+0xA38D31: the pause menu, the map, the title)
    Cutscene,    // another scripted camera (a cutscene, a dialogue, a finisher's own camera)
    Unreadable,  // the gameplay camera, its matrix unreadable
    Warp,        // only a warp (a spawn, a fast travel's placement)
    VrMenu,      // no SetPose of the main view while the mod's VR menu is up (its pause)
    NoSetPose,   // no SetPose of the main view, and no VR menu (a load, the game's own pause)
};
inline constexpr int kUnposedCount = 6;

inline const char* UnposedName(Unposed u) {
    switch (u) {
        case Unposed::GameMenu: return "a game menu or the map";
        case Unposed::Cutscene: return "a cutscene or scripted camera";
        case Unposed::Unreadable: return "the gameplay camera unreadable";
        case Unposed::Warp: return "a warp only";
        case Unposed::VrMenu: return "the VR menu's pause (no SetPose)";
        case Unposed::NoSetPose: return "no SetPose of the main view (a load or a pause)";
    }
    return "?";
}

// The camera hook's counts of main-view SetPoses it left unposed (CameraProbe.h MainSkips).
struct MainSkips {
    uint64_t menu = 0, cutscene = 0, unreadable = 0, warp = 0;
};

// Why a tick was not posed, from the counts at this frame end and at the last one.
inline Unposed UnposedWhy(const MainSkips& now, const MainSkips& before, bool vrMenu) {
    if (now.menu != before.menu) return Unposed::GameMenu;
    if (now.cutscene != before.cutscene) return Unposed::Cutscene;
    if (now.unreadable != before.unreadable) return Unposed::Unreadable;
    if (now.warp != before.warp) return Unposed::Warp;
    return vrMenu ? Unposed::VrMenu : Unposed::NoSetPose;
}

inline constexpr uint64_t kNoPairWarnMs = 10000;

struct NoPairWatch {
    uint64_t since = 0;    // the window's start (ms), 0 before the first tick
    uint64_t ticks = 0;    // 3D ticks under `on` with the eyes
    uint64_t counts[6] = {};  // by NoPair
    void Add(NoPair why, uint64_t now) {
        if (since == 0) since = now;
        ++ticks;
        ++counts[static_cast<int>(why)];
    }
    uint64_t Missing() const { return ticks - counts[static_cast<int>(NoPair::None)]; }
    // True when the window is over (kNoPairWarnMs) and the warning is due: ticks without a pair
    // while the game's AA is temporal. The window starts over either way.
    bool Due(uint64_t now, bool temporal) {
        if (since == 0 || now - since < kNoPairWarnMs) return false;
        const bool due = temporal && Missing() > 0;
        if (!due) Clear(now);
        return due;
    }
    void Clear(uint64_t now) {
        since = now;
        ticks = 0;
        for (uint64_t& c : counts) c = 0;
    }
};

// Mid-run: 3D ticks under `on` that should have had a pair and had none (skipped, off), for
// kStallMs of them in a row: the pairs stopped. Ticks the camera hook did not pose (menus, the
// pause screen, cutscenes, loading) and the health's own pauses (Backoff, which ends in a
// failure of its own) neither count nor break the run; a pair starts it over. One tick adds at
// most kStallStepMs (a hitch or a load between ticks is not a stall).
inline constexpr uint64_t kStallMs = 30000;
inline constexpr uint64_t kStallStepMs = 250;

struct PairStall {
    uint64_t last = 0;  // the last tick's time (ms), 0 before the first
    uint64_t ms = 0;    // time without a pair, counted
    // One 3D tick under `on` at `now`, and why it had no pair. True when the pairs have
    // stopped for kStallMs.
    bool Add(NoPair why, uint64_t now) {
        const uint64_t step = last != 0 && now > last ? now - last : 0;
        last = now;
        switch (why) {
            case NoPair::None:
                ms = 0;
                return false;
            case NoPair::NotPosed:
            case NoPair::NotLeft:
            case NoPair::Paused:
                return false;
            default:
                ms += step < kStallStepMs ? step : kStallStepMs;
                return ms >= kStallMs;
        }
    }
    void Reset() { last = 0, ms = 0; }
};

// Events per second over a span in milliseconds (0 for an empty span).
inline double PerSecond(uint64_t count, uint64_t ms) {
    return ms ? 1000.0 * static_cast<double>(count) / static_cast<double>(ms) : 0.0;
}

}  // namespace tsv::syncstereo
