#pragma once

// The VR controllers straight into the game's own pad object, with no virtual gamepad
// (the default from 2026-12-15; vr_input.txt `vigem` for the legacy virtual pad; the research: build/housekeeping/captures/OPENXR-INPUT-RESEARCH-2026-12-06.md).
//
// The game never merges two pads: the pad that changed last is the player's only one
// (NxInput +0x44B740), so ViGEm's virtual pad and a real pad fight. Sucker Punch's
// PadManager (+0x1DDDB30, 4 pads 0x89C0 apart from +0x30) writes a PS4-style bitset at
// pad +0x79C0 from whichever device is live (+0x53F170), then its edge step +0x53EE90 makes
// the press and release edges and their times. The mod ORs its bits into that bitset at
// the start of the edge step, writes the triggers (+0x835C, +0x8360) and the sticks (bytes
// 0..255, through the stick step +0x53E790): the real pad and the VR controllers merge, a
// press lands on an exact game frame, and no driver is needed.
//
// Also the read-only probe (input_probe.txt, log prefix "inputprobe:").
//
// Pure logic only (no game or Windows code): pad_inject_selftest.
//
// The offsets (tools/signature_targets.txt, the Input* rows; each found at its place by its
// bytes, else by its signature, and the data through the code that uses it):
//   code: the edge step 0x53EE90, the stick step 0x53E790, the pad's update 0x53DA10 (its
//   mapper call 0x53DAF8, its edge-step call 0x53DD1F), PadManager::Update 0x53E100, the stick
//   curves' use 0x53F3CB, BtnkToBit 0x5375C0, the btnk column 0x519CF0 and mode 0x51A8D0,
//   NxInput's getter 0x409270, SetInputMode 0x44CC20, ClearBtnkPressed 0x5356B0, the XInput
//   poll's checks 0x497E45, the glyph family 0x539039, NxInput's GetButtonState 0x448D60 and
//   GetAnalog 0x448B30.
//   data: PadManager 0x1DDDB30, the input settings 0x1CF52B0 (the same object as
//   CraftInventory's), NxInput's holder 0x19AD000, NxInput's vtable 0x110F5A8, the stick curves
//   0x149E6A0 and 0x149E6B0, the keyboard flag 0x149D218, the glyph family 0x149D21C, XInput
//   loaded 0x19C7378, enabled 0x149A95C, XInputGetState 0x19C7388.

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/SigScan.h"
#include "xr/InputPath.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::padinject {

// --- The game's pad object (November build v1053.9.1110.1020) --------------------------------

// The raw bits (Nx key -> bit, the table at +0x1130170): a PS4 layout. 16 and 17 are the
// touch pad's contacts, 61 the touch emulation's.
enum Bit : int {
    kUp = 1, kDown = 2, kLeft = 3, kRight = 4,
    kY = 5, kA = 6, kX = 7, kB = 8,
    kLB = 9, kLT = 10, kRB = 11, kRT = 12,
    kStart = 13, kL3 = 14, kR3 = 15, kBack = 18,
};
inline constexpr uint64_t Mask(int bit) { return bit >= 0 && bit < 64 ? 1ull << bit : 0; }

inline constexpr uint32_t kPadsAt = 0x30;      // PadManager + 0x30: pad 0
inline constexpr uint32_t kPadStride = 0x89C0;
inline constexpr int kPadCount = 4;
inline constexpr uint32_t kPadPlayer = 0x8;     // int: the Nx player, < 0 none
inline constexpr uint32_t kPadEnabled = 0xC;    // byte
inline constexpr uint32_t kPadBits = 0x79C0;    // 128 bits: down now
inline constexpr uint32_t kPadPrevious = 0x79D0;
inline constexpr uint32_t kPadPressed = 0x79E0;  // pressed edges
inline constexpr uint32_t kPadReleased = 0x79F0;
inline constexpr uint32_t kPadConsumed = 0x7A00;
inline constexpr uint32_t kPadL2 = 0x835C;      // float 0..1
inline constexpr uint32_t kPadR2 = 0x8360;
inline constexpr uint32_t kLeftStick = 0xA4;    // the stick step's first argument
inline constexpr uint32_t kRightStick = 0x28F4;

// NxInput, [[holder] + 0xB0] (vtable +0x110F5A8).
inline constexpr uint32_t kNxFromHolder = 0xB0;
inline constexpr uint32_t kNxPrimary = 0x820;   // int: the primary user (vtable +0x78)
inline constexpr uint32_t kNxPlayers = 0x690;   // 0x14 per player
inline constexpr uint32_t kNxPlayerSize = 0x14;
inline constexpr uint32_t kNxMainPad = 0x4;     // int: the pad that changed last (+0x694)
inline constexpr uint32_t kNxActive = 0x8;      // int: 1 keyboard and mouse, 2 pad
inline constexpr uint32_t kNxForced = 0xC;      // int: 0 auto, 1 keyboard and mouse, 2 pad
inline constexpr uint32_t kNxPads = 0x590;      // 20 NxGamepad pointers
inline constexpr int kNxPadSlots = 20;
inline constexpr uint32_t kNxBlockedObject = 0x890;  // input blocked (vtable +0x278): the
inline constexpr uint32_t kNxBlockedFlag = 0x848;    // qword here set and the byte here set
inline constexpr uint32_t kNxSlotPrimary = 0x78;
inline constexpr uint32_t kNxSlotSetMode = 0x90;
inline constexpr uint32_t kNxSlotButtonState = 0xD8;  // GetButtonState(nx, key, player)
inline constexpr uint32_t kNxSlotAnalog = 0xE0;       // GetAnalog(nx, key, player): float
// IsPlayerConnected(nx, player) (+0x44AB00): true in auto mode or keyboard mode; in the forced
// gamepad mode only if the player's main pad (+0x694) is there and connected. The pad's update
// (+0x53DA10 -> +0x540300) copies it into the pad's enabled byte (+0xC) every frame.
inline constexpr uint32_t kNxSlotConnected = 0xD0;
inline constexpr uint32_t kGamepadConnected = 0x79;   // NxGamepad: byte
inline constexpr uint32_t kGamepadType = 0x100;       // int: 0 XInput, 1/2 Sce, 3 Steam, 7..11 WGI
inline constexpr uint32_t kGamepadKind = 0x104;

inline uint32_t NxPlayerField(int player, uint32_t field) {
    return kNxPlayers + static_cast<uint32_t>(player) * kNxPlayerSize + field;
}

// The game's crouch (stealth): btnk 6 (and 9), on B (Circle) in every pad preset, as the dodge
// (btnk 0x14). Only the keyboard column (4) tells them apart (32 and 40). The mod maps it
// through the game's own mapper +0x5375C0 with the live column and mode, so presets apply.
inline constexpr int kCrouchBtnk = 0x06;
inline constexpr int kCrouchFrames = 4;  // held this many game frames: one press
inline constexpr int kBtnkCount = 0xB5;

// 2026-12-14 (v0.3.3, the owner: "crouch still broken"). The log of 16:42:39 to 16:43:00: the one
// crouch press made while the game was in its keyboard column (4) went in as bit 32 and crouched
// the samurai (the movement set became the crouch's, F50C99EF28, in 2 ms); every press after the
// VR controllers moved the game to the pad column (0) went in as bit 8, B, and each was followed
// within 1 ms by an ability ask on the carried weapon with reason 117 (the dodge's) and no crouch,
// 12 presses in 20 s. In the pad columns the crouch (btnks 6 and 9) and the dodge (0x0A and 0x14)
// share bit 8, and the dodge takes it first; only the keyboard column gives the crouch a bit of
// its own (32; the dodge is 40). So the crouch's press is ALWAYS the keyboard column's bit, and
// for kCrouchRemapMs from the press the game's btnk mapper (+0x5375C0) is told to read the
// crouch's btnks (6 to 9, all 32 in that column) through the keyboard column: the game sees
// exactly the keyboard's crouch key, which is what worked, and B is not touched.
inline constexpr int kKeyboardColumn = 4;
inline constexpr uint64_t kCrouchRemapMs = 350;  // the game takes a press up to 0.25 s old

inline bool IsCrouchBtnk(int btnk) { return btnk >= 0x06 && btnk <= 0x09; }

// --- crouch_direct (docs/OPENXR-ONLY.md step 1): the game's own crouch toggle, asked directly --

// 2026-12-15 08:24 (v0.3.3 + the keyboard-column press above): every press of bit 32 in the pad
// column, with the mapper moving the crouch's btnks to the keyboard column (262 lookups moved in
// each window), still did not crouch. Why [static, build v1053.9.1110.1020]: a btnk read
// (FIsBtnkPressed +0x536970, and its siblings) first asks +0x5362F0 whether the input context
// allows it: the btnk in the context's btnk mask ([ctx+0x50]) AND the MAPPED BIT in its raw-bit
// mask ([ctx+0x70]) [static]. That mask holds the live column's bits [inferred: bit 32 pressed
// worked only while the game itself was in the keyboard column], so in the pad column the read
// is false however bit 32 is set. A button press cannot reach the crouch in the pad column
// without B (the dodge's) or R3.
//
// The game's crouch toggle itself [static]: the hero skill's update reads
// FIsBtnkPressed(ctx [skill+0x48], btnk 8 (the stealth binding), max age) at +0x904AD6; on a yes
// and the Stealth permission (+0x8E87A0(.., 0)), it asks the stance 2 (crouched, the movement set
// F50C99EF28) when [skill+0x660] is not 2, else the stance 3 (standing, 10AC0C): the game's own
// toggle, with the game's own conditions. crouch_direct answers YES to that one read (by its
// return address, +0x904ADB) once per ask, so the game crouches or stands exactly as for its own
// button, with no pad bit at all. The ask lapses after kCrouchAskMs if the reader did not run
// (a move, a menu): then the old press, logged.
inline constexpr uint32_t kBtnkPressedRva = 0x536970;      // FIsBtnkPressed(ctx, btnk, max age)
inline constexpr uint32_t kCrouchReadAt = 0x904ACD;        // mov edx,8; mov rcx,[r15+0x48]; call
inline constexpr uint32_t kCrouchReadReturn = 0x904ADB;    // the call's return address
inline constexpr uint8_t kCrouchReadBytes[] = {0xBA, 0x08, 0x00, 0x00, 0x00,
                                               0x49, 0x8B, 0x4F, 0x48, 0xE8};
inline constexpr uint8_t kBtnkPressedBytes[] = {0x48, 0x89, 0x74, 0x24, 0x10, 0x57,
                                                0x48, 0x83, 0xEC, 0x30};
inline constexpr int kCrouchReadBtnk = 0x08;
inline constexpr uint64_t kCrouchAskMs = 500;

// The code at the crouch's read is the game's own (`code` from kCrouchReadAt, 14 bytes: the
// bytes, then the call's rel32 to FIsBtnkPressed).
inline bool CrouchReadMatches(const uint8_t* code, uint32_t at = kCrouchReadAt) {
    if (!code) return false;
    for (size_t i = 0; i < sizeof(kCrouchReadBytes); ++i) {
        if (code[i] != kCrouchReadBytes[i]) return false;
    }
    int32_t rel = 0;
    std::memcpy(&rel, code + sizeof(kCrouchReadBytes), 4);
    const int64_t target = static_cast<int64_t>(at) + static_cast<int64_t>(sizeof(kCrouchReadBytes)) + 4 + rel;
    return target == kBtnkPressedRva && at + sizeof(kCrouchReadBytes) + 4 == kCrouchReadReturn;
}

// One ask at a time: Ask on the mod's thread, Take in the game's read (any game thread), Lapsed
// on the game's pad step. 0: none waiting.
class CrouchAsk {
public:
    void Ask(uint64_t now) { until_.store(now + kCrouchAskMs, std::memory_order_release); }
    // The game's read of `btnk`; `atReader`: from the crouch toggle's own call. True: answer yes.
    bool Take(int btnk, bool atReader, uint64_t now) {
        if (btnk != kCrouchReadBtnk || !atReader) return false;
        uint64_t until = until_.load(std::memory_order_acquire);
        if (until == 0 || now >= until) return false;
        return until_.compare_exchange_strong(until, 0, std::memory_order_acq_rel);
    }
    // The ask ran out unanswered (then it is gone).
    bool Lapsed(uint64_t now) {
        uint64_t until = until_.load(std::memory_order_acquire);
        if (until == 0 || now < until) return false;
        return until_.compare_exchange_strong(until, 0, std::memory_order_acq_rel);
    }
    bool Waiting() const { return until_.load(std::memory_order_acquire) != 0; }

private:
    std::atomic<uint64_t> until_{0};
};

// The column the game's btnk mapper should use: the keyboard's for the crouch's btnks while the
// mod's crouch press is on (`window`), else the game's own.
inline int CrouchColumn(int btnk, int column, bool window) {
    return window && IsCrouchBtnk(btnk) ? kKeyboardColumn : column;
}

// What the game does with R3 (bit 15) in the pad presets (the btnk table +0x1130200): the
// right stick click's tap used to pass it.
inline const char* BtnkName(int btnk) {
    switch (btnk) {
        case 0x03: return "run";
        case 0x04: return "jump";
        case 0x06: case 0x09: return "stealth (crouch)";
        case 0x07: case 0x08: return "stealth (its second binding)";
        case 0x0D: return "concentration (the bow's focus)";
        case 0x0F: return "switch reticle";
        case 0x10: return "attack1";
        case 0x11: return "attack2";
        case 0x12: return "block";
        case 0x13: return "call horse";
        case 0x14: return "dash (dodge)";
        case 0x15: return "focus";
        case 0x16: return "heal";
        case 0x17: return "standoff";
        case 0x19: return "quick fire";
        case 0x1A: return "ranged aim";
        case 0x1B: return "ranged fire";
        case 0x4F: return "menu L3";
        case 0x50: return "menu R3";
        case 0x64: return "a menu's R3 action";
        default: return btnk >= 0x9B && btnk <= 0xB4 ? "a raw button" : nullptr;
    }
}

// --- The mod's pad as bits -----------------------------------------------------------------------

// The digital buttons of a GamepadState as raw bits (the triggers are TriggerBits').
inline uint64_t ButtonBits(const input::GamepadState& s) {
    uint64_t b = 0;
    if (s.dpadUp) b |= Mask(kUp);
    if (s.dpadDown) b |= Mask(kDown);
    if (s.dpadLeft) b |= Mask(kLeft);
    if (s.dpadRight) b |= Mask(kRight);
    if (s.y) b |= Mask(kY);
    if (s.a) b |= Mask(kA);
    if (s.x) b |= Mask(kX);
    if (s.b) b |= Mask(kB);
    if (s.leftShoulder) b |= Mask(kLB);
    if (s.rightShoulder) b |= Mask(kRB);
    if (s.start) b |= Mask(kStart);
    if (s.leftThumb) b |= Mask(kL3);
    if (s.rightThumb) b |= Mask(kR3);
    if (s.back) b |= Mask(kBack);
    return b;
}

// LT and RT as bits, with a little hysteresis, as the game's own (+0x537110) does for a pad.
struct TriggerBits {
    static constexpr float kOn = 0.5f;
    static constexpr float kOff = 0.3f;
    bool lt = false;
    bool rt = false;
    uint64_t Update(float left, float right) {
        lt = left >= (lt ? kOff : kOn);
        rt = right >= (rt ? kOff : kOn);
        return (lt ? Mask(kLT) : 0) | (rt ? Mask(kRT) : 0);
    }
};

// Frame-exact presses. The mod's pad changes on its own thread, the game reads it once a
// frame: a press shorter than a frame still shows for one frame, and a release and press
// again inside one frame (a re-press while the game saw it down) shows up for one frame,
// then down. `level` is the mod's bits now, `rises` the bits that went down since the last
// frame.
struct FrameLatch {
    uint64_t pending = 0;  // presses to show once the game has seen the bit up
    uint64_t shown = 0;    // what the game was given last frame
    uint64_t Step(uint64_t level, uint64_t rises) {
        const uint64_t p = pending | rises;
        const uint64_t gap = p & shown;  // pressed again while shown down: one frame up first
        const uint64_t out = (level | p) & ~gap;
        pending = gap;
        shown = out;
        return out;
    }
    void Reset() { pending = shown = 0; }
};

// --- Sticks ------------------------------------------------------------------------------------

// +0x4CFAC0: a curve {in0, in1, out0, out1}, as the game maps an axis to a byte (x: -1..1 to
// 0..255; y: 1..-1 to 0..255, up is 0).
inline float Curve(const float c[4], float v) {
    const float span = c[1] - c[0];
    if (std::fabs(span) < 1e-6f) return v > c[0] ? c[3] : c[2];
    float t = (v - c[0]) / span;
    if (!(t >= 0.0f)) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return (c[3] - c[2]) * t + c[2];
}

// The byte the game makes of an axis (cvttss2si, then the low byte).
inline uint8_t CurveByte(const float c[4], float v) {
    if (!std::isfinite(v)) v = 0.0f;
    float f = Curve(c, v);
    if (!(f >= 0.0f)) f = 0.0f;
    if (f > 255.0f) f = 255.0f;
    return static_cast<uint8_t>(static_cast<int>(f));
}

// The game's XInput pad (the ViGEm path's) shapes each stick before the curve above: a radial
// dead zone of XInput's standard size (left 7849, right 8689 of 32767), rescaled so the edge of
// the dead zone is 0 and full is 1, each axis then clamped to -1..1 (static read of the build
// v1053.9.1110.1020: +0x497890, the left stick at +0x497A06 with 1/24918 = 4.0132e-5, the right
// at +0x4978C5 with 1/24078 = 4.1532e-5; the dead zones at the pad's +0xE4 and +0xE8). The mod's
// sticks go straight to the curve in PadInject (they never pass that pad), so without this a
// small push walked the samurai that ViGEm kept still, and a half push ran sooner (the owner,
// 2026-12-15: "movement works ... but needs polish"). XInputStick gives PadInject the same.
inline constexpr int kXInputLeftDeadzone = 7849;
inline constexpr int kXInputRightDeadzone = 8689;

struct StickAxes {
    float x = 0.0f;
    float y = 0.0f;
};

inline StickAxes XInputStick(float x, float y, int deadzone) {
    auto raw = [](float v) {  // as the virtual pad sent it (ViGEmGamepad.cpp Axis)
        if (!std::isfinite(v)) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        return static_cast<float>(static_cast<int>(v * 32767.0f));
    };
    const float sx = raw(x), sy = raw(y);
    const float m2 = sx * sx + sy * sy;
    const float dz = static_cast<float>(deadzone);
    StickAxes out;
    if (m2 <= dz * dz) return out;
    const float scale = 1.0f / (32767.0f - dz);
    const float m = std::sqrt(m2);
    auto clamp = [](float v) { return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v; };
    out.x = clamp((sx - sx / m * dz) * scale);
    out.y = clamp((sy - sy / m * dz) * scale);
    return out;
}

struct StickBytes {
    uint8_t x = 127;
    uint8_t y = 127;
};

inline float Deflection(StickBytes s) {
    const float dx = static_cast<float>(s.x) - 127.5f;
    const float dy = static_cast<float>(s.y) - 127.5f;
    return dx * dx + dy * dy;
}

// The real pad's stick and the mod's: the one pushed further wins (the real one on a tie).
inline StickBytes MergeStick(StickBytes game, StickBytes mod) {
    return Deflection(mod) > Deflection(game) ? mod : game;
}

// Triggers: the further pressed.
inline float MergeTrigger(float game, float mod) {
    if (!std::isfinite(mod)) return game;
    if (!std::isfinite(game)) return mod;
    return mod > game ? mod : game;
}

// Packing for the atomics between the threads: four axes in -1..1 as int16, two triggers
// in 0..1 as uint16.
inline uint64_t PackSticks(float lx, float ly, float rx, float ry) {
    auto q = [](float v) -> uint64_t {
        if (!std::isfinite(v)) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        return static_cast<uint16_t>(static_cast<int16_t>(std::lround(v * 32767.0f)));
    };
    return q(lx) | q(ly) << 16 | q(rx) << 32 | q(ry) << 48;
}
inline float UnpackAxis(uint64_t packed, int i) {
    const int16_t v = static_cast<int16_t>(static_cast<uint16_t>(packed >> (16 * i)));
    return static_cast<float>(v) / 32767.0f;
}
inline uint32_t PackTriggers(float lt, float rt) {
    auto q = [](float v) -> uint32_t {
        if (!std::isfinite(v) || v < 0.0f) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        return static_cast<uint32_t>(std::lround(v * 65535.0f));
    };
    return q(lt) | q(rt) << 16;
}
inline float UnpackTrigger(uint32_t packed, int i) {
    return static_cast<float>((packed >> (16 * i)) & 0xFFFF) / 65535.0f;
}

// --- vr_input.txt and the choice of the way in -----------------------------------------------

struct Settings {
    bool exists = false;
    bool direct = false;         // `direct`: the old word for the game's own pad object, now the
                                 // default anyway (kept so old files read the same)
    bool vigem = false;          // `vigem` (or `vigem on`): the virtual pad, legacy (inputpath)
    bool ignoreBlocked = false;  // `ignore_blocked`: inject even while NxInput says blocked
    bool rawSticks = false;      // `raw_sticks`: the sticks as read, without XInput's dead zone
};

inline Settings ParseSettings(bool exists, const std::string& text) {
    Settings s;
    s.exists = exists;
    std::string word;
    auto take = [&] {
        if (word == "direct") s.direct = true;
        if (word == "ignore_blocked") s.ignoreBlocked = true;
        if (word == "raw_sticks") s.rawSticks = true;
        word.clear();
    };
    for (char c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || c == '_') {
            word += c;
        } else {
            take();
        }
    }
    take();
    s.vigem = inputpath::VigemAsked(text);
    if (s.vigem) s.direct = false;
    return s;
}

enum class Backend : uint8_t { None, Vigem, Direct };

inline const char* BackendName(Backend b) {
    switch (b) {
        case Backend::Vigem: return "the virtual pad (ViGEm, legacy)";
        case Backend::Direct: return "the game's own pad object (PadInject, no driver)";
        default: return "none";
    }
}

// From 2026-12-15 (ViGEmBus deprecated): the game's own pad object whenever it is found, unless
// `vigem` asks for the virtual pad and it connected. The virtual pad otherwise only as the
// fallback when the game's pad object is not found (another game build) and ViGEmBus is there.
inline Backend Choose(const Settings& s, bool vigemConnected, bool directReady) {
    if (s.vigem && vigemConnected) return Backend::Vigem;
    if (directReady) return Backend::Direct;
    if (vigemConnected) return Backend::Vigem;
    return Backend::None;
}

// Whether input::Start tries the virtual pad at all: asked, or the game's pad object not there.
inline bool TryVigem(const Settings& s, bool directReady) { return s.vigem || !directReady; }

// --- Finding the game's pieces -----------------------------------------------------------------

// A piece of the game's code at its known offset, and its bytes there. Not there (another
// build), the signature of the same name in core/Signatures.h finds it, and the bytes are
// checked again where it is.
struct Piece {
    const char* name;  // also the name in tools/signature_targets.txt
    uint32_t rva;
    const char* pattern;
};

// The edge step: once per pad per frame, from the pad's update +0x53DA10 (+0x53DD22).
inline constexpr Piece kPadEdges{"InputPadEdges", 0x53EE90,
    "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 10 0F 10 81 C0 79 00 00"};
// The stick step (stick, x byte, y byte, ...).
inline constexpr Piece kPadStick{"InputPadStick", 0x53E790,
    "48 8B C4 55 53 41 54 41 56 41 57 48 8D 68 B1 48 81 EC A0 00 00 00 0F 29 70 B8 4D 8B E1"};
// In the pad's update: mode(settings), column(settings), BtnkToBit(padmgr, 0x34, column, mode).
inline constexpr Piece kPadMapCall{"InputPadMapCall", 0x53DAF8,
    "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 8B D8 E8 ?? ?? ?? ?? 44 8B C0 8D 55 "
    "34 44 8B CB 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ??"};
// The pad's update calls the edge step, then +0x53FDD0.
inline constexpr Piece kPadEdgesCall{"InputPadEdgesCall", 0x53DD1F,
    "48 8B CF E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 39 6F 08 7D 11"};
// In +0x53F170: the y curve, the x curve, then the left stick's step.
inline constexpr Piece kStickCurves{"InputStickCurves", 0x53F3CB,
    "41 0F 28 C9 48 8D 0D ?? ?? ?? ?? 49 8D BE A0 79 00 00 49 8D B6 9C 79 00 00 E8 ?? ?? ?? ?? 0F "
    "28 CE 48 8D 0D ?? ?? ?? ?? F3 0F 2C D8 E8 ?? ?? ?? ?? 49 8D 8E A4 00 00 00 48 89 7C 24 28 4D 8D "
    "8E 98 79 00 00 44 0F B6 C3 48 89 74 24 20 F3 0F 2C D0 E8 ?? ?? ?? ??"};
inline constexpr const char* kBtnkToBitBytes =
    "48 83 EC 08 4C 63 D2 4D 63 D8 41 83 FA FF 75 07 33 C0 48 83 C4 08 C3";
inline constexpr const char* kColumnBytes =
    "80 3D ?? ?? ?? ?? 00 8B 81 8C 00 00 00 74 06 B8 04 00 00 00 C3";
inline constexpr const char* kModeBytes =
    "80 3D ?? ?? ?? ?? 00 75 10 80 3D ?? ?? ?? ?? 00 75 07 8B 81 90 00 00 00 C3";
// NxInput's getter: [[holder] + 0xB0].
inline constexpr Piece kNxGetter{"InputNxGetter", 0x409270,
    "48 8B 05 ?? ?? ?? ?? 48 8B 80 B0 00 00 00 C3"};
// SetInputMode(nx, player, mode) (NxInput vtable +0x90).
inline constexpr Piece kSetMode{"InputSetMode", 0x44CC20,
    "48 83 EC 28 48 63 C2 48 83 C0 54 48 8D 04 80 4C 8D 0C 81 45 89 41 0C 41 83 E8 01"};
// ClearBtnkPressed(ctx, btnk): a move took its press (the probe).
inline constexpr Piece kClearPressed{"InputClearPressed", 0x5356B0,
    "48 89 74 24 10 57 48 83 EC 20 48 8B F1 4C 8D 05 ?? ?? ?? ?? 48 83 C1 48 8B FA"};
inline constexpr uint32_t kClearPressedMapperCall = 0x51;
// The XInput poll: loaded, enabled, and the call of XInputGetState (the probe).
inline constexpr Piece kXInputPoll{"InputXInputPoll", 0x497E45,
    "80 3D ?? ?? ?? ?? 00 48 8B D9 0F 84 ?? ?? ?? ?? 80 3D ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? 48 89 7C "
    "24 68 48 8D 54 24 30 0F B6 79 79 8B 89 1C 01 00 00 FF 15 ?? ?? ?? ??"};
// The glyph family with no pad (the probe).
inline constexpr Piece kGlyphFamily{"InputGlyphFamily", 0x539039,
    "8B 05 ?? ?? ?? ?? 48 83 C4 28 C3 8B 80 00 01 00 00 FF C8 83 F8 0A"};
// NxInput's GetButtonState and GetAnalog (the probe patches their vtable slots).
inline constexpr const char* kNxReadBytes =
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 63 DA 48 8B F9 49 63 F0 81 FB E8 03 00 00 0F 84";
inline constexpr const char* kNxPrimaryBytes = "8B 81 20 08 00 00 C3";
inline constexpr const char* kNxConnectedBytes =
    "83 FA 13 77 ?? 48 63 C2 48 83 C0 54 48 8D 04 80 83 7C 81 0C 00";

// The root cause of "can't move" with no pad at all (headset, 2026-12-15 09:45): the mod puts
// the game in the forced gamepad mode (SetInputMode, so the pad's update reads the pad path
// +0x53F170, whose stick step +0x53E790 carries the sticks). With no pad device, the player's
// main pad is -1, so IsPlayerConnected says no, the pad's enabled byte goes to 0 on the next
// frame, and the pad is never the primary user's again: the mod's bits and sticks stop (one pad
// step in the whole session). So while the mod keeps the game in gamepad mode for its live VR
// controllers, IsPlayerConnected says yes for that player (the vtable slot wrapped, as the
// probe's reads are). The game's own answer always wins when it is yes.
inline bool SayConnected(bool gameSays, int player, int modPlayer) {
    return gameSays || (modPlayer >= 0 && player == modPlayer);
}

// The stick bytes that reached the game (left x, y, right x, y), packed, for the 10 s line.
inline uint32_t PackStickBytes(uint8_t lx, uint8_t ly, uint8_t rx, uint8_t ry) {
    return static_cast<uint32_t>(lx) | static_cast<uint32_t>(ly) << 8 | static_cast<uint32_t>(rx) << 16 |
           static_cast<uint32_t>(ry) << 24;
}
inline uint8_t StickByte(uint32_t packed, int i) { return static_cast<uint8_t>(packed >> (8 * i)); }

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

// Where a rel32 in an instruction `size` long at `rva` leads (disp at `dispAt`).
inline uint32_t Target(uint32_t rva, const uint8_t* insn, size_t dispAt, size_t size) {
    return static_cast<uint32_t>(static_cast<int64_t>(rva) + static_cast<int64_t>(size) +
                                 Int32At(insn + dispAt));
}

struct Found {
    // Code
    uint32_t padEdges = 0, padStick = 0, mapper = 0, column = 0, mode = 0, setMode = 0;
    uint32_t clearPressed = 0;
    // Data
    uint32_t padManager = 0, settings = 0, holder = 0, keyboardActive = 0, inputFlags = 0;
    uint32_t curveX = 0, curveY = 0, glyph = 0, xinputLoaded = 0, xinputEnabled = 0;
    uint32_t xinputGetState = 0;
    bool edgesCalled = false;  // the pad's update calls the edge step found
    bool stickCalled = false;  // +0x53F170 calls the stick step found
    // The bits and the crouch: the edge step, the mapper and its inputs, NxInput.
    bool inject() const {
        return padEdges && edgesCalled && mapper && column && mode && padManager && settings &&
               holder;
    }
    bool sticks() const { return inject() && padStick && stickCalled && curveX && curveY; }
};

// `fetch(rva, size)`: the image's bytes or nullptr. `findSig(name)`: the rva the signature of
// that name gives when it matches exactly once, or 0.
template <typename Fetch, typename FindSig>
Found Locate(Fetch&& fetch, FindSig&& findSig) {
    Found f;
    const auto at = [&](const Piece& p) -> uint32_t {
        const size_t n = PatternSize(p.pattern);
        if (n && Matches(fetch(p.rva, n), p.pattern)) return p.rva;
        const uint32_t moved = findSig(p.name);
        return moved && Matches(fetch(moved, n), p.pattern) ? moved : 0;
    };
    const auto codeAt = [&](uint32_t rva, const char* pattern) -> bool {
        return rva && Matches(fetch(rva, PatternSize(pattern)), pattern);
    };
    f.padEdges = at(kPadEdges);
    f.padStick = at(kPadStick);
    if (const uint32_t c = at(kPadMapCall)) {
        const uint8_t* b = fetch(c, PatternSize(kPadMapCall.pattern));
        const uint32_t settings = Target(c, b, 3, 7);
        const uint32_t mode = Target(c + 7, b + 7, 1, 5);
        const uint32_t settings2 = Target(c + 12, b + 12, 3, 7);
        const uint32_t column = Target(c + 21, b + 21, 1, 5);
        const uint32_t padManager = Target(c + 35, b + 35, 3, 7);
        const uint32_t mapper = Target(c + 42, b + 42, 1, 5);
        if (settings == settings2 && codeAt(mode, kModeBytes) && codeAt(column, kColumnBytes) &&
            codeAt(mapper, kBtnkToBitBytes)) {
            f.settings = settings;
            f.mode = mode;
            f.column = column;
            f.mapper = mapper;
            f.padManager = padManager;
            const uint8_t* cb = fetch(column, 7);
            f.keyboardActive = Target(column, cb, 2, 7);
            const uint8_t* mb = fetch(mode + 9, 7);
            f.inputFlags = Target(mode + 9, mb, 2, 7) - 1;  // +0x1DD4C6C..70: the probe
        }
    }
    if (const uint32_t c = at(kPadEdgesCall); c && f.padEdges) {
        const uint8_t* b = fetch(c, PatternSize(kPadEdgesCall.pattern));
        f.edgesCalled = Target(c + 3, b + 3, 1, 5) == f.padEdges;
    }
    if (const uint32_t c = at(kStickCurves)) {
        const uint8_t* b = fetch(c, PatternSize(kStickCurves.pattern));
        f.curveY = Target(c + 4, b + 4, 3, 7);
        f.curveX = Target(c + 33, b + 33, 3, 7);
        f.stickCalled = f.padStick && Target(c + 81, b + 81, 1, 5) == f.padStick;
    }
    if (const uint32_t c = at(kNxGetter)) {
        f.holder = Target(c, fetch(c, 7), 3, 7);
    }
    f.setMode = at(kSetMode);
    // Its siblings (FIsBtnkPressed and the others) start the same way: it is the one that calls
    // the mapper at +0x51 (no signature can tell them apart; the probe only).
    if (const uint32_t c = at(kClearPressed); c && f.mapper) {
        const uint8_t* call = fetch(c + kClearPressedMapperCall, 5);
        if (call && call[0] == 0xE8 && Target(c + kClearPressedMapperCall, call, 1, 5) == f.mapper) {
            f.clearPressed = c;
        }
    }
    if (const uint32_t c = at(kXInputPoll)) {
        const uint8_t* b = fetch(c, PatternSize(kXInputPoll.pattern));
        f.xinputLoaded = Target(c, b, 2, 7);
        f.xinputEnabled = Target(c + 16, b + 16, 2, 7);
        f.xinputGetState = Target(c + 49, b + 49, 2, 6);
    }
    if (const uint32_t c = at(kGlyphFamily)) {
        f.glyph = Target(c, fetch(c, 6), 2, 6);
    }
    return f;
}

// --- Logs --------------------------------------------------------------------------------------

inline const char* BitName(int bit) {
    switch (bit) {
        case kUp: return "Up";
        case kDown: return "Down";
        case kLeft: return "Left";
        case kRight: return "Right";
        case kY: return "Y";
        case kA: return "A";
        case kX: return "X";
        case kB: return "B";
        case kLB: return "LB";
        case kLT: return "LT";
        case kRB: return "RB";
        case kRT: return "RT";
        case kStart: return "Start";
        case kL3: return "L3";
        case kR3: return "R3";
        case 16: return "Touch1";
        case 17: return "Touch2";
        case kBack: return "Back";
        default: return nullptr;
    }
}

// "LB X bit40": the bits by their pad names, the others by number. `hi` is bits 64..127.
inline void BitNames(uint64_t lo, uint64_t hi, char* out, size_t size) {
    if (!out || size == 0) return;
    out[0] = '\0';
    size_t used = 0;
    for (int i = 0; i < 128 && used + 1 < size; ++i) {
        const bool on = i < 64 ? (lo >> i) & 1 : (hi >> (i - 64)) & 1;
        if (!on) continue;
        const char* name = BitName(i);
        const int n = name ? std::snprintf(out + used, size - used, "%s%s", used ? " " : "", name)
                           : std::snprintf(out + used, size - used, "%sbit%d", used ? " " : "", i);
        if (n < 0) break;
        used += static_cast<size_t>(n);
        if (used >= size) {
            out[size - 1] = '\0';
            break;
        }
    }
    if (used == 0) std::snprintf(out, size, "none");
}

// The probe's stick log: at most `perSecond` lines a second for each stick, and only when
// its bytes changed.
struct StickLogGate {
    uint64_t lastMs = 0;
    StickBytes last{};
    bool said = false;
    bool Take(StickBytes now, uint64_t ms, int perSecond) {
        if (said && now.x == last.x && now.y == last.y) return false;
        if (said && ms - lastMs < static_cast<uint64_t>(1000 / (perSecond > 0 ? perSecond : 1))) {
            return false;
        }
        said = true;
        last = now;
        lastMs = ms;
        return true;
    }
};

}  // namespace tsv::padinject
