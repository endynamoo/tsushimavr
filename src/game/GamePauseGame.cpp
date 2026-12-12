#include "game/GamePauseGame.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "common/Log.h"
#include "game/HeapWatchGame.h"
#include "game/GameMenuGame.h"

namespace tsv::gamepause {
namespace {

// [static, build v1053.9.1110.1020; GamePause.h]
constexpr uintptr_t kGame = 0x1ED1FD0;  // the game object
constexpr uintptr_t kAll = 0x80F24, kReason1 = 0x80F38, kReason2 = 0x80F3C, kReason4 = 0x80F40;
// Unpause(game, reasons) +0x59AE50: its start, down to "sub dword [rcx+80F24h], 1; mov esi, edx;
// mov rbx, rcx; jns; mov [rcx+80F24h], ebp".
constexpr uintptr_t kUnpause = 0x59AE50;
constexpr uint8_t kUnpauseBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x48, 0x83, 0xEC, 0x20, 0x33,
                                     0xED, 0x48, 0x89, 0x74, 0x24, 0x30, 0x83, 0xA9, 0x24, 0x0F, 0x08,
                                     0x00, 0x01, 0x8B, 0xF2, 0x48, 0x8B, 0xD9, 0x79, 0x08, 0x89, 0xA9,
                                     0x24, 0x0F, 0x08, 0x00};
// The warp's Done (+0x914ADE): "mov edx, [rsi+218h]; lea rcx, [game]; shr edx, 2; and edx, 1;
// call Unpause": the game object and Unpause, as the game's own call names them.
constexpr uintptr_t kWarpUnpauseAt = 0x914ADE;
constexpr uint8_t kWarpUnpauseBytes[] = {0x8B, 0x96, 0x18, 0x02, 0x00, 0x00, 0x48, 0x8D, 0x0D, 0xE5,
                                         0xD4, 0x5B, 0x01, 0xC1, 0xEA, 0x02, 0x83, 0xE2, 0x01, 0xE8,
                                         0x5A, 0x63, 0xC8, 0xFF};

using UnpauseFn = void(__fastcall*)(uintptr_t game, int reasons);

int g_ready = -1;  // game thread: -1 not looked for, 0 not as expected, 1 found

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Same(uintptr_t at, const uint8_t* bytes, size_t n) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(at), bytes, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadInt(uintptr_t at, int* out) {
    __try {
        *out = *reinterpret_cast<const int*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallUnpause(uintptr_t fn, uintptr_t game) {
    __try {
        reinterpret_cast<UnpauseFn>(fn)(game, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool FindCode() {
    if (g_ready >= 0) return g_ready == 1;
    const uintptr_t base = Base();
    const bool ok = Same(base + kUnpause, kUnpauseBytes, sizeof(kUnpauseBytes)) &&
                    Same(base + kWarpUnpauseAt, kWarpUnpauseBytes, sizeof(kWarpUnpauseBytes));
    g_ready = ok ? 1 : 0;
    Log("game pause: %s",
        ok ? "the game's pause count (game +0x80F24) and its Unpause (+0x59AE50) found"
           : "the game's Unpause or the warp's call to it is NOT as expected (another game build?): "
             "the game's pauses are never touched");
    return ok;
}

}  // namespace

Counts Read(bool* menuUp) {
    Counts c;
    if (menuUp) {
        int up = 0;
        *menuUp = gamemenu::MenuScreens(&up) && up > 0;
    }
    if (!FindCode()) return c;
    const uintptr_t game = Base() + kGame;
    Counts r;
    if (ReadInt(game + kAll, &r.all) && ReadInt(game + kReason1, &r.reason1) &&
        ReadInt(game + kReason2, &r.reason2) && ReadInt(game + kReason4, &r.reason4)) {
        c = r;
    }
    return c;
}

int LetGoStray(int most, std::string* before, std::string* after) {
    bool menu = false;
    Counts c = Read(&menu);
    if (before) *before = Describe(c) + (menu ? ", a menu screen up" : "");
    int done = 0;
    while (done < most && Stray(c, menu) > 0) {
        tsv::heapwatch::Event("pause: a stray pause let go");
        if (!CallUnpause(Base() + kUnpause, Base() + kGame)) break;
        ++done;
        c = Read(&menu);
    }
    if (after) *after = Describe(c) + (menu ? ", a menu screen up" : "");
    return done;
}

}  // namespace tsv::gamepause
