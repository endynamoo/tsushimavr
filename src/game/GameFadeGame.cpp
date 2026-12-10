#include "game/GameFadeGame.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "common/Log.h"
#include "game/GameFade.h"
#include "game/GamePiecesGame.h"

namespace tsv::gamefade {
namespace {

int g_ready = -1;  // game thread: -1 not looked for, 0 not as expected, 1 found
uintptr_t g_fade = 0;
uintptr_t g_reset = 0;

bool FindCode() {
    if (g_ready >= 0) return g_ready == 1;
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    pieces::Found found[kPieceCount];
    const bool all = pieces::FindAll("game fade", kPieces, kPieceCount, found);
    // The world mode's black must be this fade's +0x10 (the layout the pieces stand for).
    const bool agree = all && found[kPieceWorldMode].data == found[kPieceFade].data + kBlackAt;
    g_ready = agree ? 1 : 0;
    if (agree) {
        g_fade = base + found[kPieceFade].data;
        g_reset = base + found[kPieceReset].at;
    }
    Log("game fade: %s", agree ? "the game's full-screen fade, its layers and its reset found"
                         : all ? "the world mode does not read this fade's black (another game build?): "
                                 "the game's fade is never touched"
                               : "a piece is NOT found (another game build?): the game's fade is never "
                                 "touched");
    return agree;
}

bool ReadBytes(uintptr_t from, void* to, size_t n) {
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteBytes(uintptr_t to, const void* from, size_t n) {
    __try {
        std::memcpy(reinterpret_cast<void*>(to), from, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using ResetFn = void(__fastcall*)(uintptr_t fade);

bool CallReset(uintptr_t fn, uintptr_t fade) {
    __try {
        reinterpret_cast<ResetFn>(fn)(fade);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadFade(Fade* out) {
    uint8_t bytes[kFadeBytes] = {};
    if (!FindCode() || !ReadBytes(g_fade, bytes, sizeof(bytes))) return false;
    *out = Parse(bytes);
    return true;
}

}  // namespace

int HeldBlack(std::string* describe) {
    Fade f;
    if (!ReadFade(&f)) return -1;
    if (describe) *describe = Describe(f);
    return HoldsBlack(f) ? 1 : 0;
}

bool LetGo(std::string* before, std::string* after) {
    Fade f;
    if (!ReadFade(&f)) return false;
    if (before) *before = Describe(f);
    const unsigned mask = ClearMask(f);
    if (!HoldsBlack(f) && !mask) return false;
    bool ok = true;
    if (mask & kResetMask) ok = CallReset(g_reset, g_fade) && ok;
    if (mask & 1u) {
        uint8_t idle[kLayerSize];
        IdleLayerBytes(idle);
        ok = WriteBytes(g_fade + kLayersAt, idle, sizeof(idle)) && ok;
    }
    Fade now;
    if (after) *after = ReadFade(&now) ? Describe(now) : "not read";
    return ok && mask != 0;
}

}  // namespace tsv::gamefade
