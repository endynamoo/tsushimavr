#pragma once
// Native stereo, workstream A (docs/NATIVE-STEREO.md B12-A): the CPU-written buffers and the
// used-up values the two renders of a tick share. Pure helpers (no game memory, no hooks), so
// that tests/stereo_buffers_selftest.cpp checks them, and the places in the exe they depend on.
// The game side is src/game/StereoBuffersGame.cpp. Each fix is its own word in
// native_stereo.txt, off by default; without `on` nothing here runs.
//
// What the exe says (build v1053.9.1110.1020, static disassembly) [static]:
// - The frame counter +0x1A06750 is added to once a tick, at the tick's start; the second render
//   does not run that part, so both renders of a tick see the same counter.
// - Frame end (+0x577980) flips the render frame's parity words (+0x149F3F0 +8 and +0xC: each
//   := 1 - itself, +0x5779ED..+0x577A04) at every call, so what is indexed by them (for example
//   +0x33C7F58 and +0x33C7FA0) already alternates between the left and the right render.
// - The AA object's (+0x338AF90) 24 instance streams at +0x1D4B0 are indexed by the FRAME
//   COUNTER's parity (`and eax, 0x80000001` = counter % 2, times 12, plus the stream): in the
//   reset (+0x6179BD), the writer (+0x607648) and the binder (+0x609080). Not by the parity
//   words. So both renders of a tick write the same 12 streams, and the scheduler's begin, called
//   by frame begin (+0x577AB1 -> +0x4D7EB0), resets them at +0x4D82CF (`lea rcx, AA; call
//   +0x617940`: each stream's cursor to 0, its first buffer mapped again) in BOTH renders: the
//   right eye's instance data is written over the left eye's from the start, while the GPU may
//   still be reading the left eye's.
// - A stream is 0x38 bytes, made by the AA object's init (+0x618B10, `mov ecx, 0x38; call
//   +0x4BE1A0`): +0x00 cursor (int32, `lock xadd`), +0x04 buffer in use, +0x08 the buffers'
//   array (8-byte pointers to 0x20-byte buffer objects), +0x10 their count, +0x18 the qword 5,
//   +0x1C the array's room (the vector grow +0x4EB310 reads it at +0x14 of +0x08), +0x20 an
//   SRW lock, +0x28 the mapped pointer of the buffer in use, +0x30 the stride, +0x34 the
//   elements per buffer (0x40000 / stride). With no buffer (+0x10 == 0) the reset makes the
//   first itself (+0x6179E7: constructor +0x7E2340, allocator +0x7E2A20 with flags 4, tag 0x2D,
//   pushed by +0x4EB310); a full one gets another (+0x6075D0). Nothing frees a stream: the init
//   writes the 24 slots, the rest only reads them.
// - The shadow and light buffers (+0x33C8010 and +0x33C8030) are two 0x20-byte buffer objects
//   of the shadow manager (+0x33B3080 + 0x14F90 / + 0x14FB0), made once (+0x653AE1: allocator
//   +0x7E2A20 with 0x40, 0x100, 0x40, flags 4, tag 0x27: 256 matrices of 64 bytes) and picked by
//   `counter & 1` (+0x643E8A, the upload; +0x64D2B9 and +0x664AF2, the binds). The upload
//   (+0x643E80, the tick's call at +0x4C4FEF, so a call of the second render too) copies the
//   CPU array [+0x33C7FF8] (count +0x33C8000) into the buffer of this parity: the same buffer in
//   both renders.
//
// The fixes:
// - own_streams=1: the right render gets its own 12 streams per parity (2 x 12, made here as
//   the init makes them, empty: the game's own reset and grow then make their buffers). They are
//   put into this parity's 12 slots at the scheduler's begin of the second render (just before
//   the reset) and the game's put back at the next frame end's hook (a whole left render later,
//   on the other parity; nothing between reads this parity's slots).
// - own_light=1: the right render gets its own two shadow/light buffers (the constructor and
//   allocator with the game's arguments); the 0x20-byte object of this parity is swapped with
//   the right eye's at the same place, and back at the next frame end's hook.
// - view_bank=probe|restore: the spec's used-up view values [spec, places NOT verified, see
//   kViewBank]: banked at the left render's scheduler begin, compared just before the second
//   render; `restore` writes back the 4-byte words that changed (not those that look like
//   pointers).

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::stereobuf {

using syncstereo::Matches;
using syncstereo::PatternSize;
using syncstereo::RelTarget;

// --- The words (native_stereo.txt; read twice a second, live) ----------------------------------

enum class ViewBank : uint8_t { Off = 0, Probe = 1, Restore = 2 };

struct Words {
    bool ownStreams = false;  // own_streams=1
    bool ownLight = false;    // own_light=1
    ViewBank viewBank = ViewBank::Off;  // view_bank=probe|restore
};

inline const char* ViewBankName(ViewBank v) {
    return v == ViewBank::Probe ? "probe" : v == ViewBank::Restore ? "restore" : "off";
}

inline bool Same(const Words& a, const Words& b) {
    return a.ownStreams == b.ownStreams && a.ownLight == b.ownLight && a.viewBank == b.viewBank;
}

inline bool YesWord(const std::string& v) {
    return v == "1" || v == "on" || v == "yes";
}

// The keys own_streams=, own_light=, view_bank= in native_stereo.txt's text (as ParseSwitch reads
// its own: '#' comments, `key=value` or `key value`, any case). Other lines are left alone; the
// last of each key wins. No file: all off.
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
            line = syncstereo::LowerAscii(line.substr(first));
            line.resize(line.find_last_not_of(" \t") + 1);
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                const std::string key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                const std::string value = from == std::string::npos ? "" : line.substr(from);
                if (key == "own_streams") {
                    w.ownStreams = YesWord(value);
                } else if (key == "own_light") {
                    w.ownLight = YesWord(value);
                } else if (key == "view_bank") {
                    if (value == "probe") w.viewBank = ViewBank::Probe;
                    else if (value == "restore") w.viewBank = ViewBank::Restore;
                    else if (value == "off" || value == "0" || value == "none") w.viewBank = ViewBank::Off;
                }
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// --- The places [static] ------------------------------------------------------------------------

inline constexpr uint32_t kFrameCounter = syncstereo::kFrameCounter;  // +0x1A06750
inline constexpr uint32_t kAaObject = syncstereo::kAaObject;          // +0x338AF90

// The scheduler's begin (frame begin's +0x577AB1 -> +0x4D7EB0), where it resets the AA object's
// streams: `lea rcx, [AA]; call +0x617940`. The hook is on the lea (7 bytes).
inline constexpr uint32_t kResetSite = 0x4D82CF;
inline constexpr uint32_t kStreamReset = 0x617940;
inline constexpr uint32_t kStreamSlots = 0x1D4B0;   // in the AA object: 2 x 12 pointers
inline constexpr int kStreams = 12;                 // per parity
inline constexpr size_t kStreamSize = 0x38;
inline constexpr uint32_t kStreamQword18 = 5;       // +0x18 as the init writes it
inline constexpr uint32_t kStreamBufferBytes = 0x40000;  // elements = this / stride

// The shadow manager's two shadow/light buffers.
inline constexpr uint32_t kShadowManager = 0x33B3080;
inline constexpr uint32_t kLightBuffers = 0x14F90;  // + parity * 0x20
inline constexpr uint32_t kLightBuffersAt = kShadowManager + kLightBuffers;  // +0x33C8010
inline constexpr size_t kBufferObject = 0x20;
inline constexpr uint32_t kLightUpload = 0x643E80;
inline constexpr uint32_t kLightUploadCall = 0x4C4FE8;  // the tick: lea rcx, [manager]; call
inline constexpr uint32_t kLightMake = 0x653AE1;        // the manager's init: both allocations
inline constexpr uint32_t kBufferCtor = 0x7E2340;
inline constexpr uint32_t kBufferAlloc = 0x7E2A20;
// The allocator's arguments for these buffers, as +0x653AE1 passes them: (buffer, 0x40, 0x100,
// 0x40, [rsp+0x20] 4, [rsp+0x28] 0x27).
inline constexpr int kLightStride = 0x40;
inline constexpr int kLightCount = 0x100;
inline constexpr int kLightR9 = 0x40;
inline constexpr int kLightFlags = 4;
inline constexpr int kLightTag = 0x27;

// The spec's used-up view values [spec]. NOT verified: no instruction in the exe addresses
// +0x34B73D0 +0x3270, +0x1EF1370 or +0x1EF13B0 (directly or as a this pointer's displacement);
// +0x3318 is used only by a worker of another object (+0x34B78D0's, +0x7873B0); +0x2E8 only as
// [r12+0x2E8] in +0x781C85 (r12 not followed). Their sizes are not known: each is watched as a
// window of kViewWindow bytes, only read unless view_bank=restore.
inline constexpr uint32_t kViewObject = 0x34B73D0;
inline constexpr uint32_t kViewBank[] = {kViewObject + 0x2E8, kViewObject + 0x3270,
                                         kViewObject + 0x3318, 0x1EF1370, 0x1EF13B0};
inline constexpr int kViewWindows = static_cast<int>(sizeof(kViewBank) / sizeof(kViewBank[0]));
inline constexpr size_t kViewWindow = 0x40;
inline constexpr const char* kViewNames[kViewWindows] = {
    "+0x34B73D0+0x2E8", "+0x34B73D0+0x3270", "+0x34B73D0+0x3318", "+0x1EF1370", "+0x1EF13B0"};

struct Piece {
    uint32_t rva;
    const char* pattern;
};

inline constexpr Piece kPieces[] = {
    // The reset's call in the scheduler's begin.
    {kResetSite, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 63 B7 50 5C 2B 00"},
    // The reset: counter % 2 * 12 + stream, the slot at +0x1D4B0; a stream with no buffer gets
    // its first (0x20 bytes, constructor, allocator).
    {kStreamReset, "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57"},
    {0x6179BD, "48 8B F5 8B 05 ?? ?? ?? ?? 25 01 00 00 80 7D 07 FF C8 83 C8 FE FF C0 48 63 C8 "
               "48 8D 04 49 48 8D 0C 86 48 8B BC CB B0 D4 01 00 39 6F 10 75 54 B9 20 00 00 00"},
    // The writer: the same index.
    {0x607648, "8B 05 ?? ?? ?? ?? 41 8B E9 48 8B F2 25 01 00 00 80 7D 07 FF C8 83 C8 FE FF C0 "
               "48 98 4C 8D 0C 40 49 63 C0 4A 8D 14 88 48 8B 9C D1 B0 D4 01 00"},
    // The init's streams: 0x38 bytes, +0x08 0, +0x10 0, +0x18 5, +0x20 0, +0x28 0, +0x30 stride.
    {0x618B10, "B9 38 00 00 00 E8 ?? ?? ?? ?? 4C 8B C0 48 85 C0 74 30 8B 4C 9D 30 4C 89 60 08 "
               "44 89 60 10 48 C7 40 18 05 00 00 00 4C 89 60 20 4C 89 60 28 89 48 30 4C 89 20 "
               "B8 00 00 04 00"},
    // The upload of the shadow/light buffer: counter & 1, * 0x20, + 0x14F90.
    {kLightUpload, "48 89 5C 24 08 57 48 83 EC 20 8B 05 ?? ?? ?? ?? 48 8B F9 83 E0 01 48 81 C1 90 "
                   "4F 01 00 48 C1 E0 05 48 03 C8"},
    {kLightUploadCall, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ??"},
    // Their making: (0x40, 0x100, 0x40, 4, 0x27) at +0x14F90 and +0x14FB0.
    {kLightMake, "BA 40 00 00 00 C7 44 24 28 27 00 00 00 44 8B CA 89 7B 08 48 8D 8E 90 4F 01 00 C7 "
                 "44 24 20 04 00 00 00 41 B8 00 01 00 00 E8 ?? ?? ?? ?? BA 40 00 00 00 C7 44 24 28 "
                 "27 00 00 00 44 8B CA C7 44 24 20 04 00 00 00 48 8D 8E B0 4F 01 00 41 B8 00 01 00 "
                 "00 E8 ?? ?? ?? ??"},
    // The buffer object's constructor (all of it) and the allocator's start.
    {kBufferCtor, "33 C0 48 C7 41 10 FF FF FF FF 88 41 1C 48 89 01 48 89 41 08 8B 41 1C 25 FF E2 "
                  "FF FF C7 41 18 FF FF FF FF 0F BA E8 09 89 41 1C 48 8B C1 C3"},
    {kBufferAlloc, "48 89 5C 24 10 48 89 6C 24 18 56 57 41 56 48 83 EC 30 8B 74 24 70"},
};

// What was found (each fix needs its own part).
struct Places {
    bool streams = false;  // own_streams: the reset's site, the reset, the writer, the init
    bool light = false;    // own_light: the upload and its call, the making, ctor and allocator
};

// `fetch(rva, size)` returns the exe's bytes or nullptr (SyncStereo.h's FetchText or memory).
template <typename Fetch>
bool PieceOk(const Piece& p, Fetch&& fetch) {
    const size_t n = PatternSize(p.pattern);
    return n && Matches(fetch(p.rva, n), p.pattern);
}

template <typename Fetch>
Places CheckPlaces(Fetch&& fetch) {
    Places out;
    bool ok[std::size(kPieces)] = {};
    for (size_t i = 0; i < std::size(kPieces); ++i) ok[i] = PieceOk(kPieces[i], fetch);
    out.streams =
        ok[0] && ok[1] && ok[2] && ok[3] && ok[4] &&
        RelTarget(kResetSite, 3, 7, fetch) == kAaObject &&
        RelTarget(kResetSite + 7, 1, 5, fetch) == kStreamReset &&
        RelTarget(0x6179C0, 2, 6, fetch) == kFrameCounter &&
        RelTarget(0x607648, 2, 6, fetch) == kFrameCounter &&
        RelTarget(0x618B15, 1, 5, fetch) == RelTarget(0x6179F1, 1, 5, fetch) &&  // one allocator
        RelTarget(0x6179FE, 1, 5, fetch) == kBufferCtor &&
        RelTarget(0x617A2D, 1, 5, fetch) == kBufferAlloc;
    out.light = ok[5] && ok[6] && ok[7] && ok[8] && ok[9] &&
                RelTarget(kLightUpload + 10, 2, 6, fetch) == kFrameCounter &&
                RelTarget(kLightUploadCall, 3, 7, fetch) == kShadowManager &&
                RelTarget(kLightUploadCall + 7, 1, 5, fetch) == kLightUpload &&
                RelTarget(kLightMake + 40, 1, 5, fetch) == kBufferAlloc &&
                RelTarget(kLightMake + 82, 1, 5, fetch) == kBufferAlloc;
    return out;
}

// --- The streams --------------------------------------------------------------------------------

// The game's parity for the streams: counter % 2 of a signed int (`and eax, 0x80000001; jge;
// dec; or eax, -2; inc`), so -1 for an odd negative counter. Only 0 and 1 are used here.
inline int StreamParity(int32_t counter) {
    return counter % 2;
}

// The light buffers' parity: `and eax, 1`.
inline int LightParity(int32_t counter) {
    return static_cast<int>(static_cast<uint32_t>(counter) & 1u);
}

// A slot's offset in the AA object, or -1 outside the 24.
inline int64_t SlotOffset(int parity, int stream) {
    if (parity < 0 || parity > 1 || stream < 0 || stream >= kStreams) return -1;
    return static_cast<int64_t>(kStreamSlots) + 8 * (parity * kStreams + stream);
}

inline int32_t ReadI32(const uint8_t* p) {
    int32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

inline uint64_t ReadU64(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}

// A new, empty stream as the init makes one (+0x618B10), with the stride and the elements per
// buffer of the game's stream it stands in for. False (nothing written) for a stride the game
// would not have (<= 0, or more than a buffer).
inline bool FreshStream(int32_t stride, int32_t capacity, uint8_t (&out)[kStreamSize]) {
    if (stride <= 0 || stride > static_cast<int32_t>(kStreamBufferBytes) || capacity <= 0) return false;
    std::memset(out, 0, sizeof(out));
    const uint64_t five = kStreamQword18;
    std::memcpy(out + 0x18, &five, 8);
    std::memcpy(out + 0x30, &stride, 4);
    std::memcpy(out + 0x34, &capacity, 4);
    return true;
}

// Whether a game stream looks like one (its stride, room and buffer count as the init and the
// reset leave them), read as kStreamSize bytes.
inline bool LooksLikeStream(const uint8_t* s) {
    const int32_t stride = ReadI32(s + 0x30), capacity = ReadI32(s + 0x34), count = ReadI32(s + 0x10);
    return stride > 0 && stride <= static_cast<int32_t>(kStreamBufferBytes) && capacity > 0 &&
           capacity == static_cast<int32_t>(kStreamBufferBytes) / stride && count >= 0 &&
           count < 1 << 20;
}

// One parity's swap of 12 slots: the game's pointers banked, the right eye's put in. `slots`
// are the 12 qwords of the AA object (read, written back by the caller).
struct SlotSwap {
    uint64_t game[kStreams] = {};
    bool installed = false;
};

enum class Swap : uint8_t { Done, Already, Refused };

// Puts `ours` into `slots`: refused (nothing changed) when a slot is null or already one of
// ours (a swap not undone), or when `ours` has a null.
inline Swap Install(uint64_t (&slots)[kStreams], const uint64_t (&ours)[kStreams], SlotSwap* s) {
    if (s->installed) return Swap::Already;
    for (int i = 0; i < kStreams; ++i) {
        if (!slots[i] || !ours[i]) return Swap::Refused;
        for (int j = 0; j < kStreams; ++j) {
            if (slots[i] == ours[j]) return Swap::Refused;
        }
    }
    for (int i = 0; i < kStreams; ++i) {
        s->game[i] = slots[i];
        slots[i] = ours[i];
    }
    s->installed = true;
    return Swap::Done;
}

// Puts the game's back where a slot still holds ours; a slot the game wrote in between (its init
// again) keeps the game's new one. Returns the slots put back; the swap is undone either way.
inline int Restore(uint64_t (&slots)[kStreams], const uint64_t (&ours)[kStreams], SlotSwap* s) {
    if (!s->installed) return 0;
    int back = 0;
    for (int i = 0; i < kStreams; ++i) {
        if (slots[i] == ours[i]) {
            slots[i] = s->game[i];
            ++back;
        }
    }
    s->installed = false;
    return back;
}

// --- The shadow/light buffers ------------------------------------------------------------------

// One parity's buffer object swapped by its content (0x20 bytes): the game's banked, the right
// eye's put in; back by content, with what the game added to ours while it was in (the
// descriptor's index, +0x14, made on first use) kept in ours.
struct ObjectSwap {
    uint8_t game[kBufferObject] = {};
    bool installed = false;
};

// Ours is known by its two resource pointers (+0x00, +0x08), set by the allocator and not
// changed after.
inline bool SameResource(const uint8_t* a, const uint8_t* b) {
    return ReadU64(a) == ReadU64(b) && ReadU64(a + 8) == ReadU64(b + 8);
}

inline Swap InstallObject(uint8_t (&slot)[kBufferObject], const uint8_t (&ours)[kBufferObject],
                          ObjectSwap* s) {
    if (s->installed) return Swap::Already;
    if (!ReadU64(ours) || !ReadU64(slot) || SameResource(slot, ours)) return Swap::Refused;
    std::memcpy(s->game, slot, kBufferObject);
    std::memcpy(slot, ours, kBufferObject);
    s->installed = true;
    return Swap::Done;
}

// True when put back. When the slot no longer holds ours (the game made its buffer again), it is
// left as the game wrote it and ours is not updated.
inline bool RestoreObject(uint8_t (&slot)[kBufferObject], uint8_t (&ours)[kBufferObject],
                          ObjectSwap* s) {
    if (!s->installed) return false;
    s->installed = false;
    if (!SameResource(slot, ours)) return false;
    std::memcpy(ours, slot, kBufferObject);
    std::memcpy(slot, s->game, kBufferObject);
    return true;
}

// --- The view values ----------------------------------------------------------------------------

// A qword that looks like a user-mode pointer: its high dword 1..0x7FFF (floats and counters
// have 0 or a float's exponent there).
inline bool LooksLikePointer(uint64_t v) {
    const uint32_t high = static_cast<uint32_t>(v >> 32);
    return high >= 1 && high <= 0x7FFF;
}

struct WindowDiff {
    int changed = 0;      // 4-byte words that differ
    int pointers = 0;     // of those, in a qword that looks like a pointer (before or now)
    int first = -1;       // the first differing word's byte offset
};

// Compares a window banked at the left's frame begin with now. With `restore`, writes the
// banked words back into `now` (the caller writes it to the game), except pointer-like qwords.
inline WindowDiff CompareWindow(const uint8_t* banked, uint8_t* now, size_t size, bool restore,
                                int* restored) {
    WindowDiff d;
    for (size_t at = 0; at + 4 <= size; at += 4) {
        if (std::memcmp(banked + at, now + at, 4) == 0) continue;
        ++d.changed;
        if (d.first < 0) d.first = static_cast<int>(at);
        const size_t q = at & ~static_cast<size_t>(7);
        const bool pointer = q + 8 <= size && (LooksLikePointer(ReadU64(banked + q)) ||
                                               LooksLikePointer(ReadU64(now + q)));
        if (pointer) {
            ++d.pointers;
            continue;
        }
        if (restore) {
            std::memcpy(now + at, banked + at, 4);
            if (restored) ++*restored;
        }
    }
    return d;
}

}  // namespace tsv::stereobuf
