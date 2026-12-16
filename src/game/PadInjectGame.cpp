#include "game/PadInjectGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <intrin.h>

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "platform/ExitGuard.h"
#include "core/Signatures.h"
#include "game/GameMenuGame.h"
#include "game/HudHide.h"
#include "game/HudHideGame.h"
#include "xr/IntentLayer.h"

namespace tsv::padinject {
namespace {

constexpr const char* kName = "input: direct";
constexpr const char* kProbe = "inputprobe:";
constexpr uint64_t kLiveMs = 500;  // the mod's pad is live while it was sent this recently

using ColumnFn = int (*)(uintptr_t settings);
using MapperFn = int (*)(uintptr_t padManager, int btnk, int column, int mode);
using SetModeFn = void (*)(uintptr_t nx, int player, int mode);

uintptr_t g_base = 0;
Found g_found;
Settings g_settings;
bool g_probe = false;
std::atomic<bool> g_ready{false};
std::atomic<bool> g_sticksReady{false};
std::atomic<bool> g_full{false};

safetyhook::InlineHook g_edgesHook;
safetyhook::InlineHook g_stickHook;
safetyhook::InlineHook g_clearHook;
safetyhook::InlineHook g_mapperHook;  // the crouch's press: its btnks through the keyboard column
safetyhook::InlineHook g_pressedHook;  // crouch_direct: FIsBtnkPressed, the crouch toggle's read
CrouchAsk g_crouchAsk;                 // crouch_direct's ask (PadInject.h)
std::atomic<uint32_t> g_crouchReads{0};   // the crouch toggle's reads seen (any answer)
std::atomic<uint32_t> g_crouchAnswered{0};  // answered yes for an ask
std::atomic<uint32_t> g_crouchAnsweredSaid{0};  // CheckCrouchAsk (the game's or the pad's thread)

// From the mod's input thread (Submit, PressCrouch, NoteSent).
std::atomic<uint64_t> g_level{0};
std::atomic<uint64_t> g_rises{0};
std::atomic<uint32_t> g_triggers{0};
std::atomic<uint64_t> g_sticks{0};
std::atomic<uint64_t> g_submitMs{0};
std::atomic<uint32_t> g_crouchAsks{0};
// Until when (GetTickCount64) the game's btnk mapper reads the crouch's btnks through the keyboard
// column (PadInject.h CrouchColumn); set by the edge step at a press, read on the game's threads.
std::atomic<uint64_t> g_remapUntilMs{0};
std::atomic<uint32_t> g_remapped{0};  // crouch btnk lookups moved to the keyboard column
std::atomic<uint64_t> g_frame{0};  // the primary pad's edge steps
std::atomic<uint64_t> g_anySteps{0};
std::atomic<uint64_t> g_stickSteps{0};  // the primary pad's stick steps (both sticks)  // every pad's edge steps (the stall watch, InputPath.h)
std::atomic<uint64_t> g_sentMs[64]{};
std::atomic<uint64_t> g_sentFrame[64]{};

// The game's thread (the pad manager's update) only.
FrameLatch g_latch;
uint32_t g_crouchSeen = 0;
int g_crouchFramesLeft = 0;
int g_crouchBit = -1;
bool g_blocked = false;
bool g_forcedPad = false;  // the mod set the gamepad mode
int g_savedForced = 0;
int g_forcedPlayer = 0;
bool g_saidR3 = false;
bool g_saidLive = false;
bool g_saidNoMode = false;
uint64_t g_lastBits[kPadCount][2] = {};
uint64_t g_lastLoggedBits[kPadCount][2] = {};
uint64_t g_probeMs = 0;
std::string g_said[6];
StickLogGate g_stickGate[kPadCount][2];

// IsPlayerConnected's vtable slot (always, with the gamepad mode: PadInject.h SayConnected).
uintptr_t g_connectedSlot = 0;   // the address of slot 0xD0, once wrapped
uintptr_t g_origConnected = 0;
bool g_connectedTried = false;
bool g_connectedOk = false;
std::atomic<int> g_connectPlayer{-1};       // the player the mod keeps connected, -1 none
std::atomic<uint64_t> g_connectedYes{0};    // times the mod's yes stood for the game's no
std::atomic<uint32_t> g_stickBytes{PackStickBytes(128, 128, 128, 128)};  // reached the game

// The probe's NxInput vtable slots.
uintptr_t g_vtableSlots = 0;  // the address of slot 0xD8
uintptr_t g_origButtonState = 0;
uintptr_t g_origAnalog = 0;
bool g_vtableTried = false;
std::atomic<uintptr_t> g_callers[128]{};
std::atomic<uint32_t> g_clearLogs{0};
std::atomic<uint64_t> g_clearSecond{0};

// No C++ objects here: it must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T ReadOr(uintptr_t address, T fallback) {
    T v{};
    return Read(address, &v, sizeof(T)) ? v : fallback;
}

bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size, uint32_t* image) {
    IMAGE_DOS_HEADER dos{};
    if (!Read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!Read(ntAt, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    *image = nt.OptionalHeader.SizeOfImage;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!Read(sections + i * sizeof(IMAGE_SECTION_HEADER), &s, sizeof(s))) return false;
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

std::string ReadText(const std::wstring& path, bool* exists) {
    switches::Stream in(path, std::ios::binary);
    *exists = static_cast<bool>(in);
    return *exists ? std::string(std::istreambuf_iterator<char>(in), {}) : std::string();
}

uintptr_t Nx() {
    if (!g_found.holder) return 0;
    const uintptr_t holder = ReadOr<uintptr_t>(g_base + g_found.holder, 0);
    return holder ? ReadOr<uintptr_t>(holder + kNxFromHolder, 0) : 0;
}

uintptr_t PadAt(int i) {
    return g_base + g_found.padManager + kPadsAt + static_cast<uintptr_t>(i) * kPadStride;
}

int PadIndex(uintptr_t pad) {
    for (int i = 0; i < kPadCount; ++i) {
        if (pad == PadAt(i)) return i;
    }
    return -1;
}

// The pad of the primary user (its Nx player is NxInput's primary, and it is enabled).
bool IsPrimary(uintptr_t pad, uintptr_t nx, int* player) {
    if (!nx) return false;
    const int p = *reinterpret_cast<const int*>(pad + kPadPlayer);
    const int primary = ReadOr<int>(nx + kNxPrimary, -1);
    if (player) *player = p;
    return p >= 0 && p == primary && *reinterpret_cast<const uint8_t*>(pad + kPadEnabled) != 0;
}

int Column() {
    return reinterpret_cast<ColumnFn>(g_base + g_found.column)(g_base + g_found.settings);
}
int Mode() {
    return reinterpret_cast<ColumnFn>(g_base + g_found.mode)(g_base + g_found.settings);
}
int BitOf(int btnk, int column, int mode) {
    if (g_mapperHook) {
        return g_mapperHook.unsafe_call<int>(g_base + g_found.padManager, btnk, column, mode);
    }
    return reinterpret_cast<MapperFn>(g_base + g_found.mapper)(g_base + g_found.padManager, btnk,
                                                               column, mode);
}

static_assert(kCrouchRemapMs == 350, "the crouch press's log line says 350 ms");

// FIsBtnkPressed (+0x536970): the hero skill's crouch toggle reads btnk 8 here (+0x904AD6); a
// crouch_direct ask answers that one read yes (PadInject.h CrouchAsk).
bool OnBtnkPressed(uintptr_t ctx, int btnk, float maxAge) {
    if (btnk == kCrouchReadBtnk &&
        reinterpret_cast<uintptr_t>(_ReturnAddress()) == g_base + kCrouchReadReturn) {
        g_crouchReads.fetch_add(1, std::memory_order_relaxed);
        if (g_crouchAsk.Take(btnk, true, GetTickCount64())) {
            g_crouchAnswered.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
    }
    return g_pressedHook.unsafe_call<bool>(ctx, btnk, maxAge);
}

// The game's btnk mapper (+0x5375C0): while the mod's crouch press is on, the crouch's btnks are
// read through the keyboard column (bit 32, the crouch's alone), never B (bit 8, the dodge's too).
int OnMapper(uintptr_t padManager, int btnk, int column, int mode) {
    if (IsCrouchBtnk(btnk) && column != kKeyboardColumn) {
        const uint64_t until = g_remapUntilMs.load(std::memory_order_relaxed);
        if (until != 0 && GetTickCount64() < until) {
            g_remapped.fetch_add(1, std::memory_order_relaxed);
            column = CrouchColumn(btnk, column, true);
        }
    }
    return g_mapperHook.unsafe_call<int>(padManager, btnk, column, mode);
}

bool Live(uint64_t now) {
    const uint64_t at = g_submitMs.load(std::memory_order_relaxed);
    return g_full.load(std::memory_order_relaxed) && at != 0 && now - at < kLiveMs;
}

// --- The probe ---------------------------------------------------------------------------------

void RttiName(uintptr_t object, char* out, size_t size) {
    std::snprintf(out, size, "?");
    const uintptr_t vtable = ReadOr<uintptr_t>(object, 0);
    const uintptr_t col = vtable ? ReadOr<uintptr_t>(vtable - 8, 0) : 0;
    const uint32_t typeRva = col ? ReadOr<uint32_t>(col + 0xC, 0) : 0;
    char name[96] = {};
    if (!typeRva || !Read(g_base + typeRva + 0x10, name, sizeof(name) - 1)) return;
    name[sizeof(name) - 1] = '\0';
    const char* shown = std::strncmp(name, ".?AV", 4) == 0 ? name + 4 : name;
    std::snprintf(out, size, "%s", shown);
}

void ModuleOf(uintptr_t address, char* out, size_t size) {
    std::snprintf(out, size, "none");
    if (!address) return;
    HMODULE module = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(address), &module)) {
        std::snprintf(out, size, "no module (%llX)", static_cast<unsigned long long>(address));
        return;
    }
    char path[MAX_PATH] = {};
    GetModuleFileNameA(module, path, MAX_PATH);
    const char* slash = std::strrchr(path, '\\');
    std::snprintf(out, size, "%s", slash ? slash + 1 : path);
}

void SayIfChanged(int slot, const char* text) {
    if (g_said[slot] == text) return;
    g_said[slot] = text;
    Log("%s %s", kProbe, text);
}

void NoteCaller(uintptr_t ret, int key, int player, bool analog) {
    if (!ret) return;
    for (std::atomic<uintptr_t>& c : g_callers) {
        uintptr_t seen = c.load(std::memory_order_relaxed);
        if (seen == ret) return;
        if (seen == 0 && c.compare_exchange_strong(seen, ret)) {
            const unsigned long long rva = ret - g_base;
            const bool padManager = rva >= 0x53D000 && rva < 0x540000;
            Log("%s NxInput %s read directly from +0x%llX (key 0x%X, player %d)%s", kProbe,
                analog ? "GetAnalog" : "GetButtonState", rva, key, player,
                padManager ? ": the pad manager's own" : "");
            return;
        }
        if (seen == ret) return;  // another thread put it there first
    }
}

uint64_t OnGetButtonState(uintptr_t nx, int key, int player) {
    NoteCaller(reinterpret_cast<uintptr_t>(_ReturnAddress()), key, player, false);
    return reinterpret_cast<uint64_t (*)(uintptr_t, int, int)>(g_origButtonState)(nx, key, player);
}

float OnGetAnalog(uintptr_t nx, int key, int player) {
    NoteCaller(reinterpret_cast<uintptr_t>(_ReturnAddress()), key, player, true);
    return reinterpret_cast<float (*)(uintptr_t, int, int)>(g_origAnalog)(nx, key, player);
}

bool WriteSlot(uintptr_t slot, uintptr_t value) {
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(slot), sizeof(uintptr_t), PAGE_READWRITE, &old)) {
        return false;
    }
    *reinterpret_cast<uintptr_t*>(slot) = value;
    VirtualProtect(reinterpret_cast<void*>(slot), sizeof(uintptr_t), old, &old);
    return true;
}

bool OnIsConnected(uintptr_t nx, int player) {
    const bool game = reinterpret_cast<bool (*)(uintptr_t, int)>(g_origConnected)(nx, player);
    const bool said = SayConnected(game, player, g_connectPlayer.load(std::memory_order_relaxed));
    if (said && !game) g_connectedYes.fetch_add(1, std::memory_order_relaxed);
    return said;
}

// IsPlayerConnected's slot, wrapped once (the game's thread). False: not as expected.
bool WrapConnected(uintptr_t nx) {
    if (g_connectedTried) return g_connectedOk;
    g_connectedTried = true;
    const uintptr_t vtable = ReadOr<uintptr_t>(nx, 0);
    const uintptr_t fn = vtable ? ReadOr<uintptr_t>(vtable + kNxSlotConnected, 0) : 0;
    uint8_t bytes[24] = {};
    if (!fn || !Read(fn, bytes, sizeof(bytes)) || !Matches(bytes, kNxConnectedBytes)) {
        Log("%s: NxInput's IsPlayerConnected NOT as expected (slot 0xD0 -> +0x%llX): the game is "
            "NOT put in gamepad mode (with no pad it would turn the pad object off)",
            kName, static_cast<unsigned long long>(fn ? fn - g_base : 0));
        return false;
    }
    g_origConnected = fn;
    if (!WriteSlot(vtable + kNxSlotConnected, reinterpret_cast<uintptr_t>(&OnIsConnected))) {
        Log("%s: NxInput's IsPlayerConnected slot could not be written: no gamepad mode", kName);
        return false;
    }
    g_connectedSlot = vtable + kNxSlotConnected;
    g_connectedOk = true;
    Log("%s: NxInput's IsPlayerConnected (+0x%llX) wrapped: the player the mod keeps in gamepad "
        "mode stays connected with no pad device (its pad object keeps stepping)",
        kName, static_cast<unsigned long long>(fn - g_base));
    return true;
}

// Who reads NxInput directly (menus that skip the pad manager): its two read slots wrapped.
void PatchNxReads(uintptr_t nx) {
    if (g_vtableTried) return;
    g_vtableTried = true;
    const uintptr_t vtable = ReadOr<uintptr_t>(nx, 0);
    const uintptr_t button = ReadOr<uintptr_t>(vtable + kNxSlotButtonState, 0);
    const uintptr_t analog = ReadOr<uintptr_t>(vtable + kNxSlotAnalog, 0);
    uint8_t a[32] = {}, b[32] = {};
    if (!vtable || !Read(button, a, sizeof(a)) || !Read(analog, b, sizeof(b)) ||
        !Matches(a, kNxReadBytes) || !Matches(b, kNxReadBytes)) {
        Log("%s NxInput's read slots NOT as expected (vtable +0x%llX): who reads it directly is "
            "not logged",
            kProbe, static_cast<unsigned long long>(vtable ? vtable - g_base : 0));
        return;
    }
    g_origButtonState = button;
    g_origAnalog = analog;
    if (WriteSlot(vtable + kNxSlotButtonState, reinterpret_cast<uintptr_t>(&OnGetButtonState)) &&
        WriteSlot(vtable + kNxSlotAnalog, reinterpret_cast<uintptr_t>(&OnGetAnalog))) {
        g_vtableSlots = vtable;
        Log("%s NxInput's GetButtonState (+0x%llX) and GetAnalog (+0x%llX) wrapped: each new "
            "caller is logged once",
            kProbe, static_cast<unsigned long long>(button - g_base),
            static_cast<unsigned long long>(analog - g_base));
    } else {
        Log("%s NxInput's read slots could not be written", kProbe);
    }
}

// Once a second, on the game's thread: the devices, the main pad, the modes.
void ProbeState(uintptr_t nx, uint64_t now) {
    if (now - g_probeMs < 1000) return;
    g_probeMs = now;
    char line[1600];
    if (!nx) {
        SayIfChanged(0, "NxInput not there yet");
        return;
    }
    PatchNxReads(nx);
    const uintptr_t vtable = ReadOr<uintptr_t>(nx, 0);
    const uintptr_t primarySlot = ReadOr<uintptr_t>(vtable + kNxSlotPrimary, 0);
    const uintptr_t setModeSlot = ReadOr<uintptr_t>(vtable + kNxSlotSetMode, 0);
    uint8_t pb[8] = {};
    const bool primaryOk = Read(primarySlot, pb, sizeof(pb)) && Matches(pb, kNxPrimaryBytes);
    const bool setModeOk = g_found.setMode && setModeSlot == g_base + g_found.setMode;
    const int primary = ReadOr<int>(nx + kNxPrimary, -1);
    const bool blocked = ReadOr<uint64_t>(nx + kNxBlockedObject, 0) != 0 &&
                         ReadOr<uint8_t>(nx + kNxBlockedFlag, 0) != 0;
    std::snprintf(line, sizeof(line),
                  "NxInput %llX, vtable +0x%llX (%s, %s), primary user %d, input blocked %d",
                  static_cast<unsigned long long>(nx),
                  static_cast<unsigned long long>(vtable ? vtable - g_base : 0),
                  primaryOk ? "its primary getter as expected" : "its primary getter NOT as expected",
                  setModeOk ? "SetInputMode in slot 0x90" : "slot 0x90 is NOT SetInputMode",
                  primary, blocked ? 1 : 0);
    SayIfChanged(0, line);
    int used = std::snprintf(line, sizeof(line), "players (main pad, active device 1 KBM 2 pad, forced mode):");
    for (int p = 0; p < 4 && used > 0 && used < static_cast<int>(sizeof(line)); ++p) {
        used += std::snprintf(line + used, sizeof(line) - used, " %d: %d %d %d;", p,
                              ReadOr<int>(nx + NxPlayerField(p, kNxMainPad), -9),
                              ReadOr<int>(nx + NxPlayerField(p, kNxActive), -9),
                              ReadOr<int>(nx + NxPlayerField(p, kNxForced), -9));
    }
    SayIfChanged(1, line);
    used = std::snprintf(line, sizeof(line), "pad slots (type, kind, connected):");
    for (int i = 0; i < kNxPadSlots && used > 0 && used < static_cast<int>(sizeof(line)); ++i) {
        const uintptr_t pad = ReadOr<uintptr_t>(nx + kNxPads + i * 8, 0);
        if (!pad) continue;
        char name[64];
        RttiName(pad, name, sizeof(name));
        used += std::snprintf(line + used, sizeof(line) - used, " [%d] %s %d %d %d;", i, name,
                              ReadOr<int>(pad + kGamepadType, -9), ReadOr<int>(pad + kGamepadKind, -9),
                              ReadOr<uint8_t>(pad + kGamepadConnected, 0));
    }
    SayIfChanged(2, line);
    char module[MAX_PATH];
    ModuleOf(g_found.xinputGetState ? ReadOr<uintptr_t>(g_base + g_found.xinputGetState, 0) : 0,
             module, sizeof(module));
    uint8_t flags[5] = {};
    if (g_found.inputFlags) Read(g_base + g_found.inputFlags, flags, sizeof(flags));
    std::snprintf(line, sizeof(line),
                  "XInput loaded %d enabled %d (GetState in %s); keyboard active %d, glyph family "
                  "%d, flags +0x%X %02X %02X %02X %02X %02X; btnk column %d mode %d",
                  g_found.xinputLoaded ? ReadOr<uint8_t>(g_base + g_found.xinputLoaded, 0) : -1,
                  g_found.xinputEnabled ? ReadOr<uint8_t>(g_base + g_found.xinputEnabled, 0) : -1,
                  module,
                  g_found.keyboardActive ? ReadOr<uint8_t>(g_base + g_found.keyboardActive, 0) : -1,
                  g_found.glyph ? ReadOr<int>(g_base + g_found.glyph, -1) : -1, g_found.inputFlags,
                  flags[0], flags[1], flags[2], flags[3], flags[4], Column(), Mode());
    SayIfChanged(3, line);
    used = std::snprintf(line, sizeof(line), "pad manager pads (Nx player, enabled):");
    for (int i = 0; i < kPadCount && used > 0 && used < static_cast<int>(sizeof(line)); ++i) {
        const uintptr_t pad = PadAt(i);
        used += std::snprintf(line + used, sizeof(line) - used, " %d: %d %d;", i,
                              *reinterpret_cast<const int*>(pad + kPadPlayer),
                              *reinterpret_cast<const uint8_t*>(pad + kPadEnabled));
    }
    SayIfChanged(4, line);
}

// After the edge step: the pad's bits when they change, and the lag of the mod's presses.
void ProbeBits(uintptr_t pad, int which, bool primary, uint64_t now) {
    const uint64_t lo = *reinterpret_cast<const uint64_t*>(pad + kPadBits);
    const uint64_t hi = *reinterpret_cast<const uint64_t*>(pad + kPadBits + 8);
    const uint64_t rose = lo & ~g_lastBits[which][0];
    g_lastBits[which][0] = lo;
    g_lastBits[which][1] = hi;
    const uint64_t frame = g_frame.load(std::memory_order_relaxed);
    if (primary && rose) {
        for (int bit = 0; bit < 64; ++bit) {
            if (!((rose >> bit) & 1)) continue;
            const uint64_t sent = g_sentMs[bit].exchange(0, std::memory_order_relaxed);
            if (!sent || now - sent > 2000) continue;
            const uint64_t sentFrame = g_sentFrame[bit].load(std::memory_order_relaxed);
            char name[16];
            const char* known = BitName(bit);
            if (known) {
                std::snprintf(name, sizeof(name), "%s", known);
            } else {
                std::snprintf(name, sizeof(name), "bit%d", bit);
            }
            Log("%s lag: %s reached the game %llu frame(s), %llu ms after the mod sent it", kProbe,
                name, static_cast<unsigned long long>(frame - sentFrame),
                static_cast<unsigned long long>(now - sent));
        }
    }
    if (lo == g_lastLoggedBits[which][0] && hi == g_lastLoggedBits[which][1]) return;
    g_lastLoggedBits[which][0] = lo;
    g_lastLoggedBits[which][1] = hi;
    char bits[256], edges[256];
    BitNames(lo, hi, bits, sizeof(bits));
    BitNames(*reinterpret_cast<const uint64_t*>(pad + kPadPressed),
             *reinterpret_cast<const uint64_t*>(pad + kPadPressed + 8), edges, sizeof(edges));
    Log("%s frame %llu pad %d%s bits %s (%016llX %016llX), pressed edges %s, L2 %.2f R2 %.2f, "
        "tick %llu",
        kProbe, static_cast<unsigned long long>(frame), which, primary ? " (primary)" : "", bits,
        static_cast<unsigned long long>(hi), static_cast<unsigned long long>(lo), edges,
        *reinterpret_cast<const float*>(pad + kPadL2), *reinterpret_cast<const float*>(pad + kPadR2),
        static_cast<unsigned long long>(now));
}

uintptr_t OnClearPressed(uintptr_t ctx, int btnk) {
    const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const uint64_t second = GetTickCount64() / 1000;
    if (g_clearSecond.exchange(second, std::memory_order_relaxed) != second) {
        g_clearLogs.store(0, std::memory_order_relaxed);
    }
    if (g_clearLogs.fetch_add(1, std::memory_order_relaxed) < 40) {
        const char* name = BtnkName(btnk);
        Log("%s btnk 0x%X (%s) taken by +0x%llX, frame %llu", kProbe, btnk, name ? name : "?",
            static_cast<unsigned long long>(ret - g_base),
            static_cast<unsigned long long>(g_frame.load(std::memory_order_relaxed)));
    }
    return g_clearHook.unsafe_call<uintptr_t>(ctx, btnk);
}

// --- The injection -----------------------------------------------------------------------------

void SayR3(int column, int mode) {
    if (g_saidR3) return;
    g_saidR3 = true;
    char list[512];
    int used = 0;
    list[0] = '\0';
    for (int btnk = 0; btnk < kBtnkCount && used >= 0 && used < static_cast<int>(sizeof(list)); ++btnk) {
        if (BitOf(btnk, column, mode) != kR3) continue;
        const char* name = BtnkName(btnk);
        used += std::snprintf(list + used, sizeof(list) - used, "%s0x%02X %s", used ? ", " : "",
                              btnk, name ? name : "(not named)");
    }
    Log("crouch: the right stick click's tap is the game's crouch now, through its own pad "
        "object; the tap passed R3 (bit 15) to the game before, which in this pad preset "
        "(column %d, mode %d) is: %s",
        column, mode, used > 0 ? list : "nothing");
}

void SetGamepadMode(uintptr_t nx, int player, bool want) {
    if (!g_found.setMode) {
        if (want && !g_saidNoMode) {
            g_saidNoMode = true;
            Log("%s: SetInputMode NOT found: the game is not kept in gamepad mode (a mouse "
                "bump switches it to the keyboard's buttons)",
                kName);
        }
        return;
    }
    const auto setMode = reinterpret_cast<SetModeFn>(g_base + g_found.setMode);
    if (want) {
        // First IsPlayerConnected: forced gamepad mode with no pad device turns the pad off
        // (PadInject.h SayConnected). Not wrapped: no gamepad mode at all.
        if (!WrapConnected(nx)) return;
        g_connectPlayer.store(player, std::memory_order_relaxed);
        const int forced = ReadOr<int>(nx + NxPlayerField(player, kNxForced), 0);
        if (forced == 2) return;
        if (!g_forcedPad) {
            g_forcedPad = true;
            g_savedForced = forced;
            g_forcedPlayer = player;
        }
        setMode(nx, player, 2);
        Log("%s: the game kept in gamepad mode for player %d (its mode was %d) while the VR "
            "controllers are live",
            kName, player, forced);
    } else if (g_forcedPad) {
        g_connectPlayer.store(-1, std::memory_order_relaxed);
        g_forcedPad = false;
        setMode(nx, g_forcedPlayer, g_savedForced);
        Log("%s: the VR controllers are not live: the game's input mode back to %d", kName,
            g_savedForced);
    }
}

}  // namespace

// crouch_direct: what came of the last ask (the game's pad step, and the pad's thread too: with no
// pad stepping, its lapse must still fall back to the press). Each answer and lapse said once.
void CheckCrouchAsk(uint64_t now) {
    namespace il = xr::intentlayer;
    using xr::intents::Intent;
    using xr::intents::Result;
    const uint32_t answered = g_crouchAnswered.load(std::memory_order_relaxed);
    uint32_t said = g_crouchAnsweredSaid.load(std::memory_order_relaxed);
    if (answered != said && g_crouchAnsweredSaid.compare_exchange_strong(said, answered)) {
        Log("crouch: crouch_direct: the game's crouch toggle (+0x904AD6) took the ask: it "
            "toggles its stance itself, with its own conditions (frame %llu, %u reads of it "
            "so far)",
            static_cast<unsigned long long>(g_frame.load(std::memory_order_relaxed)),
            g_crouchReads.load(std::memory_order_relaxed));
        il::End(Intent::Crouch, Result::Took,
                "the game's crouch toggle read (+0x904AD6) answered yes: it toggles its own stance");
    }
    if (g_crouchAsk.Lapsed(now)) {
        Log("crouch: crouch_direct: the game's crouch toggle did not run within %llu ms (%u "
            "reads of it so far; a move, a menu, or not on foot): the old press instead",
            static_cast<unsigned long long>(kCrouchAskMs),
            g_crouchReads.load(std::memory_order_relaxed));
        g_crouchAsks.fetch_add(1, std::memory_order_relaxed);
        il::End(Intent::Crouch, Result::FellBack,
                "the game's crouch toggle did not read it in 500 ms: the crouch key pressed in the "
                "game's pad object");
    }
}

namespace {

void Inject(uintptr_t pad, uintptr_t nx, int player, uint64_t now) {
    const bool blocked = ReadOr<uint64_t>(nx + kNxBlockedObject, 0) != 0 &&
                         ReadOr<uint8_t>(nx + kNxBlockedFlag, 0) != 0;
    if (blocked != g_blocked) {
        g_blocked = blocked;
        Log("%s: NxInput says input is %s%s", kName, blocked ? "BLOCKED" : "no longer blocked",
            blocked ? (g_settings.ignoreBlocked ? " (vr_input.txt ignore_blocked: the mod's "
                                                  "presses go on)"
                                                : ": the mod's presses wait")
                    : "");
    }
    const bool pass = !blocked || g_settings.ignoreBlocked;
    const int column = Column();
    const int mode = Mode();
    SayR3(column, mode);
    CheckCrouchAsk(now);  // crouch_direct: what came of the last ask
    uint64_t lo = 0, hi = 0;
    const uint32_t asks = g_crouchAsks.load(std::memory_order_relaxed);
    if (asks != g_crouchSeen) {
        g_crouchSeen = asks;
        // The keyboard column's bit (32), the crouch's alone: in the pad columns the crouch is B,
        // which the dodge takes first (PadInject.h kKeyboardColumn). With the mapper hooked the
        // game reads the crouch through that column for kCrouchRemapMs; without it, the game's
        // own column as before.
        const bool remap = static_cast<bool>(g_mapperHook);
        const int pressColumn = remap ? kKeyboardColumn : column;
        g_crouchBit = BitOf(kCrouchBtnk, pressColumn, mode);
        g_crouchFramesLeft = kCrouchFrames;
        const uint32_t before = g_remapped.exchange(0, std::memory_order_relaxed);
        if (remap) g_remapUntilMs.store(now + kCrouchRemapMs, std::memory_order_relaxed);
        Log("%s: the crouch: btnk 0x%02X is bit %d (the game in column %d mode %d; pressed %s), "
            "held %d frames from frame %llu%s; the last press's window moved %u crouch lookups",
            kName, kCrouchBtnk, g_crouchBit, column, mode,
            remap ? (column == kKeyboardColumn ? "as the keyboard's crouch key"
                                               : "as the keyboard's crouch key, the game reading "
                                                 "the crouch through that column for 350 ms (B "
                                                 "untouched)")
                  : "through the game's own column: THE MAPPER IS NOT HOOKED",
            kCrouchFrames, static_cast<unsigned long long>(g_frame.load(std::memory_order_relaxed)),
            pass ? "" : " (input blocked: not seen)", before);
    }
    if (g_crouchFramesLeft > 0) {
        --g_crouchFramesLeft;
        if (g_crouchBit > 0 && g_crouchBit < 64) lo |= 1ull << g_crouchBit;
        if (g_crouchBit >= 64 && g_crouchBit < 128) hi |= 1ull << (g_crouchBit - 64);
    }
    const bool live = Live(now);
    if (live != g_saidLive) {
        g_saidLive = live;
        Log("%s: the VR controllers %s the game's pad object", kName,
            live ? "now reach" : "no longer reach");
    }
    if (live) {
        lo |= g_latch.Step(g_level.load(std::memory_order_relaxed),
                           g_rises.exchange(0, std::memory_order_relaxed));
        if (pass) {
            const uint32_t t = g_triggers.load(std::memory_order_relaxed);
            float* l2 = reinterpret_cast<float*>(pad + kPadL2);
            float* r2 = reinterpret_cast<float*>(pad + kPadR2);
            *l2 = MergeTrigger(*l2, UnpackTrigger(t, 0));
            *r2 = MergeTrigger(*r2, UnpackTrigger(t, 1));
        }
    } else {
        g_latch.Reset();
        g_rises.store(0, std::memory_order_relaxed);
    }
    SetGamepadMode(nx, player, live);
    if (pass && (lo || hi)) {
        *reinterpret_cast<uint64_t*>(pad + kPadBits) |= lo;
        *reinterpret_cast<uint64_t*>(pad + kPadBits + 8) |= hi;
    }
}

void OnPadEdges(uintptr_t pad) {
    if (exitguard::Exiting()) {
        g_edgesHook.unsafe_call<void>(pad);
        return;
    }
    const int which = PadIndex(pad);
    g_anySteps.fetch_add(1, std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    const uintptr_t nx = which >= 0 ? Nx() : 0;
    int player = -1;
    const bool primary = which >= 0 && IsPrimary(pad, nx, &player);
    if (primary) {
        g_frame.fetch_add(1, std::memory_order_relaxed);
        Inject(pad, nx, player, now);
    }
    g_edgesHook.unsafe_call<void>(pad);
    if (g_probe && which >= 0) {
        ProbeBits(pad, which, primary, now);
        if (primary || which == 0) ProbeState(nx, now);
    }
}

void OnPadStick(uintptr_t stick, uint32_t x, uint32_t y, uintptr_t a, uintptr_t b, uintptr_t c) {
    if (exitguard::Exiting()) {
        g_stickHook.unsafe_call<void>(stick, x, y, a, b, c);
        return;
    }
    StickBytes game{static_cast<uint8_t>(x), static_cast<uint8_t>(y)};
    StickBytes out = game;
    int which = -1, side = 0;
    for (int i = 0; i < kPadCount && which < 0; ++i) {
        if (stick == PadAt(i) + kLeftStick) which = i, side = 0;
        if (stick == PadAt(i) + kRightStick) which = i, side = 1;
    }
    const uint64_t now = GetTickCount64();
    bool primary = false;
    if (which >= 0) {
        primary = IsPrimary(PadAt(which), Nx(), nullptr);
        if (primary && Live(now) && (!g_blocked || g_settings.ignoreBlocked)) {
            const uint64_t s = g_sticks.load(std::memory_order_relaxed);
            float cx[4], cy[4];
            if (Read(g_base + g_found.curveX, cx, sizeof(cx)) &&
                Read(g_base + g_found.curveY, cy, sizeof(cy))) {
                const StickBytes mod{CurveByte(cx, UnpackAxis(s, side * 2)),
                                     CurveByte(cy, UnpackAxis(s, side * 2 + 1))};
                out = MergeStick(game, mod);
            }
        }
        if (primary) {
            // What reached the game, for the 10 s line (the mod's or not).
            uint32_t was = g_stickBytes.load(std::memory_order_relaxed);
            const uint32_t now2 = side == 0 ? PackStickBytes(out.x, out.y, StickByte(was, 2), StickByte(was, 3))
                                            : PackStickBytes(StickByte(was, 0), StickByte(was, 1), out.x, out.y);
            g_stickBytes.store(now2, std::memory_order_relaxed);
            g_stickSteps.fetch_add(1, std::memory_order_relaxed);
        }
        if (g_probe && g_stickGate[which][side].Take(out, now, 10)) {
            Log("%s frame %llu pad %d%s %s stick x %u y %u%s", kProbe,
                static_cast<unsigned long long>(g_frame.load(std::memory_order_relaxed)), which,
                primary ? " (primary)" : "", side ? "right" : "left", out.x, out.y,
                out.x != game.x || out.y != game.y ? " (the mod's)" : "");
        }
    }
    g_stickHook.unsafe_call<void>(stick, static_cast<uint32_t>(out.x), static_cast<uint32_t>(out.y),
                                  a, b, c);
}

void MakeStickHook() {
    if (g_stickHook || !g_found.sticks()) return;
    g_stickHook = safetyhook::create_inline(reinterpret_cast<void*>(g_base + g_found.padStick),
                                            &OnPadStick);
    g_sticksReady.store(static_cast<bool>(g_stickHook), std::memory_order_release);
    Log("%s: the stick step (+0x%X) %s", kName, g_found.padStick,
        g_stickHook ? "hooked" : "NOT hooked: the sticks stay the real pad's");
}

}  // namespace

void Install(uintptr_t base, const std::wstring& dir) {
    g_base = base;
    bool exists = false;
    const std::string text = ReadText(dir + L"vr_input.txt", &exists);
    g_settings = ParseSettings(exists, text);
    bool probeExists = false;
    ReadText(dir + L"input_probe.txt", &probeExists);
    g_probe = probeExists;
    Log("%s: vr_input.txt %s%s%s%s", kName, exists ? "says" : "not there (the game's own pad object)",
        g_settings.direct ? " direct" : "", g_settings.vigem ? " vigem" : "",
        g_settings.ignoreBlocked ? " ignore_blocked" : "");
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (!base || !ImageText(base, &textBegin, &textSize, &image)) {
        Log("%s: the game's .text NOT read: no direct input (the virtual pad only)", kName);
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (static_cast<uint64_t>(rva) + size > image) return nullptr;
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    const auto findSig = [&](const char* name) -> uint32_t {
        for (const sigs::Signature& s : sigs::kSignatures) {
            if (std::strcmp(s.name, name) != 0) continue;
            sigs::Pattern p;
            size_t where[2] = {};
            if (!sigs::Parse(s.pattern, p) ||
                sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin), textSize, p,
                              where, 1) != 1) {
                return 0;
            }
            uint32_t rva = 0;
            return sigs::Resolve(reinterpret_cast<const uint8_t*>(base + textBegin), textSize,
                                 textBegin, where[0], s, rva)
                       ? rva
                       : 0;
        }
        return 0;
    };
    g_found = Locate(fetch, findSig);
    {
        // The curves as the game ships them: x {-1, 1, 0, 255}, y {1, -1, 0, 255}.
        float cx[4] = {}, cy[4] = {};
        const bool read = g_found.curveX && g_found.curveY &&
                          Read(base + g_found.curveX, cx, sizeof(cx)) &&
                          Read(base + g_found.curveY, cy, sizeof(cy));
        if (!read || cx[0] != -1.0f || cx[1] != 1.0f || cx[3] != 255.0f || cy[0] != 1.0f ||
            cy[1] != -1.0f || cy[3] != 255.0f) {
            if (g_found.curveX) {
                Log("%s: the stick curves NOT as expected (x %.2f %.2f %.2f %.2f, y %.2f %.2f "
                    "%.2f %.2f): the sticks stay the real pad's",
                    kName, cx[0], cx[1], cx[2], cx[3], cy[0], cy[1], cy[2], cy[3]);
            }
            g_found.curveX = g_found.curveY = 0;
        }
    }
    const Found& f = g_found;
    const auto said = [](const char* what, uint32_t at, uint32_t expected) {
        Log("%s: %s %s (+0x%X%s)", kName, what, at ? "found" : "NOT found", at ? at : expected,
            at && at != expected ? ", by its signature" : "");
    };
    said("the edge step InputPadEdges", f.padEdges, kPadEdges.rva);
    Log("%s: the pad's update %s the edge step", kName,
        f.edgesCalled ? "calls" : "NOT seen calling");
    said("the stick step InputPadStick", f.padStick, kPadStick.rva);
    Log("%s: +0x53F170 %s the stick step; the stick curves %s (+0x%X, +0x%X)", kName,
        f.stickCalled ? "calls" : "NOT seen calling", f.curveX && f.curveY ? "found" : "NOT found",
        f.curveX, f.curveY);
    said("the btnk mapper", f.mapper, 0x5375C0);
    said("the btnk column", f.column, 0x519CF0);
    said("the btnk mode", f.mode, 0x51A8D0);
    said("the pad manager", f.padManager, 0x1DDDB30);
    said("the input settings", f.settings, 0x1CF52B0);
    said("NxInput's holder", f.holder, 0x19AD000);
    if (f.holder) exitguard::WatchHolder(base + f.holder);  // its teardown: the close
    said("SetInputMode", f.setMode, kSetMode.rva);
    said("the keyboard-active flag", f.keyboardActive, 0x149D218);
    said("ClearBtnkPressed (the probe)", f.clearPressed, kClearPressed.rva);
    said("the XInput flags (the probe)", f.xinputLoaded, 0x19C7378);
    said("the glyph family (the probe)", f.glyph, 0x149D21C);
    if (f.inject()) {
        g_edgesHook = safetyhook::create_inline(reinterpret_cast<void*>(base + f.padEdges),
                                                &OnPadEdges);
    }
    if (g_edgesHook && f.mapper) {
        g_mapperHook = safetyhook::create_inline(reinterpret_cast<void*>(base + f.mapper),
                                                 &OnMapper);
    }
    {
        uint8_t code[sizeof(kCrouchReadBytes) + 4] = {};
        uint8_t head[sizeof(kBtnkPressedBytes)] = {};
        const bool readOk = Read(base + kCrouchReadAt, code, sizeof(code)) &&
                            CrouchReadMatches(code);
        const bool headOk = Read(base + kBtnkPressedRva, head, sizeof(head)) &&
                            std::memcmp(head, kBtnkPressedBytes, sizeof(head)) == 0;
        if (readOk && headOk) {
            g_pressedHook = safetyhook::create_inline(
                reinterpret_cast<void*>(base + kBtnkPressedRva), &OnBtnkPressed);
        }
        Log("%s: crouch_direct: the game's crouch toggle's read (+0x%X) %s, FIsBtnkPressed "
            "(+0x%X) %s: %s",
            kName, kCrouchReadAt, readOk ? "found" : "NOT as expected", kBtnkPressedRva,
            headOk ? "found" : "NOT as expected",
            g_pressedHook ? "hooked: the crouch is asked of the game's own toggle"
                          : "NOT hooked: the crouch is the old press");
    }
    Log("%s: the btnk mapper %s", kName,
        g_mapperHook ? "hooked: the crouch's press is the keyboard column's crouch key (bit 32), "
                       "never B (the dodge's in the pad columns)"
                     : "NOT hooked: the crouch's press is the game's own column's bit (B in the "
                       "pad columns, which the dodge can take)");
    g_ready.store(static_cast<bool>(g_edgesHook), std::memory_order_release);
    Log("%s: the edge step %s", kName,
        g_edgesHook ? "hooked: the game's pad object can be reached (the right stick click's "
                      "crouch goes this way)"
                    : "NOT hooked: no direct input; the right stick click's crouch is a B press "
                      "on the virtual pad");
    if (g_probe) {
        Log("%s input_probe.txt: logging the pad's bits, the moves' presses, the sticks and the "
            "devices (nothing written to the game)",
            kProbe);
        if (g_edgesHook) MakeStickHook();
        if (f.clearPressed) {
            g_clearHook = safetyhook::create_inline(reinterpret_cast<void*>(base + f.clearPressed),
                                                    &OnClearPressed);
        }
        Log("%s ClearBtnkPressed %s", kProbe, g_clearHook ? "hooked" : "NOT hooked");
    }
}

void Uninstall() {
    g_connectPlayer.store(-1, std::memory_order_relaxed);
    if (g_connectedSlot) {
        WriteSlot(g_connectedSlot, g_origConnected);
        g_connectedSlot = 0;
    }
    if (g_vtableSlots) {
        WriteSlot(g_vtableSlots + kNxSlotButtonState, g_origButtonState);
        WriteSlot(g_vtableSlots + kNxSlotAnalog, g_origAnalog);
        g_vtableSlots = 0;
    }
}

Settings CurrentSettings() { return g_settings; }
bool Ready() { return g_ready.load(std::memory_order_acquire); }
bool SticksReady() { return g_sticksReady.load(std::memory_order_acquire); }

bool FullReady() { return Ready() && g_found.sticks(); }

bool SetFull(bool full) {
    if (!full) {
        g_full.store(false, std::memory_order_relaxed);
        return true;
    }
    if (!FullReady()) return false;
    MakeStickHook();
    if (!SticksReady()) return false;
    g_full.store(true, std::memory_order_relaxed);
    return true;
}

bool Full() { return g_full.load(std::memory_order_relaxed); }

uint64_t PrimarySteps() { return g_frame.load(std::memory_order_relaxed); }
uint64_t AnySteps() { return g_anySteps.load(std::memory_order_relaxed); }
uint64_t StickSteps() { return g_stickSteps.load(std::memory_order_relaxed); }
uint32_t StickBytesNow() { return g_stickBytes.load(std::memory_order_relaxed); }
uint64_t ConnectedYes() { return g_connectedYes.load(std::memory_order_relaxed); }

bool UserKnown() {
    const uintptr_t nx = Nx();
    return nx && ReadOr<int>(nx + kNxPrimary, -1) >= 0;
}

void Submit(const input::GamepadState& pad) {
    if (!g_full.load(std::memory_order_relaxed)) return;
    static TriggerBits triggers;
    static uint64_t previous = 0;
    uint64_t bits = ButtonBits(pad) | triggers.Update(pad.leftTrigger, pad.rightTrigger);
    float rightTrigger = pad.rightTrigger;
    {
        // hud_hide.txt (game/HudHide.h HoldGuard): the game's stance wheel opens on a held RT and
        // its tool wheel on a held RB. The mod's RT (the mount's press, the player's own trigger
        // with a sword) and RB (a gadget's throw) reach the game as presses, never held past
        // hold_rt / hold_rb ms; RT is not limited while LT aims (the bow) or a game menu is up.
        static hudhide::HoldGuard guard;
        const uint64_t now = GetTickCount64();
        int menus = 0;
        gamemenu::MenuScreens(&menus, nullptr);
        const bool lt = (bits & Mask(kLT)) != 0;
        const hudhide::HoldGuard::Out held =
            guard.Step((bits & Mask(kRT)) != 0, (bits & Mask(kRB)) != 0, lt, menus > 0, now,
                       hudhide::HoldRtMs(), hudhide::HoldRbMs());
        if (guard.RtCut()) {
            bits &= ~Mask(kRT);
            rightTrigger = 0.0f;  // the game's own threshold must not see it either
        }
        if (!held.rb) bits &= ~Mask(kRB);
        hudhide::NotePad(now, guard.RtSince(), guard.RtCut(), guard.RbSince(), guard.RbCut(), lt,
                         held.rtCutNow, held.rbCutNow);
    }
    const uint64_t rises = bits & ~previous;
    previous = bits;
    g_level.store(bits, std::memory_order_relaxed);
    if (rises) g_rises.fetch_or(rises, std::memory_order_relaxed);
    g_triggers.store(PackTriggers(pad.leftTrigger, rightTrigger), std::memory_order_relaxed);
    // The sticks shaped as the game's XInput pad shapes them (PadInject.h XInputStick): walk and
    // run as on the virtual pad. vr_input.txt `raw_sticks`: as read.
    StickAxes left{pad.leftStickX, pad.leftStickY}, right{pad.rightStickX, pad.rightStickY};
    const bool shape = !g_settings.rawSticks;
    if (shape) {
        left = XInputStick(pad.leftStickX, pad.leftStickY, kXInputLeftDeadzone);
        right = XInputStick(pad.rightStickX, pad.rightStickY, kXInputRightDeadzone);
    }
    g_sticks.store(PackSticks(left.x, left.y, right.x, right.y), std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    g_submitMs.store(now, std::memory_order_relaxed);
    {
        // Every 10 s while a stick is pushed: what was read and what the game was given.
        static uint64_t said = 0;
        const bool pushed = std::fabs(pad.leftStickX) + std::fabs(pad.leftStickY) +
                                std::fabs(pad.rightStickX) + std::fabs(pad.rightStickY) > 0.05f;
        if (pushed && now - said >= 10000) {
            said = now;
            Log("%s: sticks %s: left read (%.2f, %.2f) -> given (%.2f, %.2f), right read (%.2f, %.2f) "
                "-> given (%.2f, %.2f)%s",
                kName, shape ? "shaped as the game's XInput pad (dead zone 7849/8689 of 32767, rescaled)"
                             : "as read (vr_input.txt raw_sticks)",
                pad.leftStickX, pad.leftStickY, left.x, left.y, pad.rightStickX, pad.rightStickY,
                right.x, right.y, shape ? "" : "; the virtual pad's dead zone is not applied");
        }
    }
}

bool AskCrouchDirect() {
    if (!g_pressedHook) return false;
    g_crouchAsk.Ask(GetTickCount64());
    return true;
}

bool PressCrouch() {
    if (!Ready()) return false;
    g_crouchAsks.fetch_add(1, std::memory_order_relaxed);
    return true;
}

void NoteSent(uint64_t risingBits) {
    if (!g_probe || !risingBits) return;
    const uint64_t now = GetTickCount64();
    const uint64_t frame = g_frame.load(std::memory_order_relaxed);
    for (int bit = 0; bit < 64; ++bit) {
        if (!((risingBits >> bit) & 1)) continue;
        g_sentFrame[bit].store(frame, std::memory_order_relaxed);
        g_sentMs[bit].store(now, std::memory_order_relaxed);
    }
}

}  // namespace tsv::padinject
