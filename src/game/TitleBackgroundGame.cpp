#include "game/TitleBackgroundGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include "common/Log.h"
#include "game/TitleBackground.h"
#include "game/TitleSceneGame.h"

namespace tsv::titlebg {
namespace {

// --- The title world (docs/MAIN-MENU.md, "Which screen is the title: the title world") -----
// +0x50FD50 is IsTitleWorld(game): mov rax, <ghost_title's hash>; cmp [rcx + 0x1E9C8], rax;
// sete al; ret. Its caller at +0x659EF9 loads the game object: lea rcx, [rip + rel32]
// (+0x1ED1FD0), then call +0x50FD50. Both are checked; the object is taken from the lea.
constexpr uintptr_t kIsTitleAt = 0x50FD50;
constexpr uint8_t kIsTitleCode[] = {0x48, 0xB8, 0xEA, 0x0A, 0xD6, 0xA3, 0x19, 0xF5, 0x62, 0x03, 0x48,
                                    0x39, 0x81, 0xC8, 0xE9, 0x01, 0x00, 0x0F, 0x94, 0xC0, 0xC3};
constexpr uintptr_t kGameLeaAt = 0x659EF9;  // 48 8D 0D <rel32>; E8 <rel32 to +0x50FD50>
constexpr uintptr_t kWorldHash = 0x1E9C8;   // the game object's hash of the world loaded

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t rva, const uint8_t* bytes, size_t n) {
    uint8_t now[64] = {};
    return n <= sizeof(now) && Copy(Base() + rva, now, n) && std::memcmp(now, bytes, n) == 0;
}

// The game object from the lea at +0x659EF9, if the lea and the call after it are as expected.
uintptr_t GameObject() {
    uint8_t code[12] = {};
    if (!Copy(Base() + kGameLeaAt, code, sizeof(code))) return 0;
    if (code[0] != 0x48 || code[1] != 0x8D || code[2] != 0x0D || code[7] != 0xE8) return 0;
    int32_t lea = 0, call = 0;
    std::memcpy(&lea, code + 3, sizeof(lea));
    std::memcpy(&call, code + 8, sizeof(call));
    const uintptr_t callee = kGameLeaAt + 12 + static_cast<intptr_t>(call);
    if (callee != kIsTitleAt) return 0;
    return Base() + kGameLeaAt + 7 + static_cast<intptr_t>(lea);
}

double SinceLaunch() {
    FILETIME created{}, exited{}, kernel{}, user{}, now{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return -1.0;
    GetSystemTimeAsFileTime(&now);
    const auto ticks = [](const FILETIME& t) {
        return (static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    return static_cast<double>(ticks(now) - ticks(created)) / 1.0e7;
}

std::atomic<int> g_mode{static_cast<int>(Mode::Game)};
std::atomic<bool> g_checked{false};
std::atomic<uintptr_t> g_game{0};
int g_last = -1;     // XR thread: the last GradeNow, for the log
int g_unreadable = 0;  // XR thread: reads that failed, logged once

}  // namespace

void Start(const std::wstring& dir, bool safeMode) {
    switches::Stream file(dir, L"title_background.txt");
    const bool there = static_cast<bool>(file);
    const std::string text = there ? std::string(std::istreambuf_iterator<char>(file),
                                                 std::istreambuf_iterator<char>())
                                   : std::string();
    int bad = 0;
    const Settings settings = Parse(text, &bad);
    // title_scene.txt (legends or mission) shows Legends' real scene behind the title: the
    // grade is not drawn over it (titlescene::Start runs first).
    const bool scene = titlescene::ShowsScene();
    const Mode mode = safeMode || scene ? Mode::Game : settings.mode;

    const bool isTitle = Same(kIsTitleAt, kIsTitleCode, sizeof(kIsTitleCode));
    const uintptr_t game = GameObject();
    const bool checked = isTitle && game != 0;
    g_game.store(checked ? game : 0, std::memory_order_relaxed);
    g_checked.store(checked, std::memory_order_relaxed);
    g_mode.store(static_cast<int>(mode), std::memory_order_relaxed);

    const char* source = there ? (text.empty() ? "title_background.txt, empty: the default"
                                               : "title_background.txt")
                               : "no title_background.txt: the default";
    if (!checked) {
        Log("title background: NOT available: IsTitleWorld +0x%X %s, its caller's game object "
            "+0x%X %s (another game build?); the title is the game's (%s, %s)",
            static_cast<unsigned>(kIsTitleAt), isTitle ? "matches" : "DIFFERS",
            static_cast<unsigned>(kGameLeaAt), game ? "matches" : "DIFFERS",
            ModeName(settings.mode), source);
        return;
    }
    if (mode == Mode::Legends) {
        Log("title background: LEGENDS (%s, %d lines not understood): while the title world is "
            "loaded, its image in the headset is drawn in the Legends red (the game object "
            "+0x%llX, its world hash at +0x%X; the window keeps the game's image; \"game\" in "
            "title_background.txt keeps the katana in the grass)",
            source, bad, static_cast<unsigned long long>(game - Base()),
            static_cast<unsigned>(kWorldHash));
    } else if (scene) {
        Log("title background: off: title_scene.txt shows Legends' own scene behind the title "
            "(%s, %d lines not understood)", source, bad);
    } else {
        Log("title background: the game's (%s%s, %d lines not understood)",
            safeMode ? "safe mode" : source,
            safeMode && settings.mode == Mode::Legends ? ", legends asked for" : "", bad);
    }
}

bool Wanted() {
    return g_checked.load(std::memory_order_relaxed) &&
           g_mode.load(std::memory_order_relaxed) == static_cast<int>(Mode::Legends);
}

bool GradeNow(bool playView) {
    if (!Wanted()) return false;
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    uint64_t hash = 0;
    const bool known = Copy(game + kWorldHash, &hash, sizeof(hash));
    if (!known && g_unreadable++ == 0) {
        Log("title background: the world's hash could not be read (+0x%llX): no grade",
            static_cast<unsigned long long>(game + kWorldHash - Base()));
    }
    const bool on = GradeOn(Mode::Legends, true, known, hash, playView);
    if (static_cast<int>(on) != g_last) {
        if (g_last != -1 || on) {
            Log("title background: %s at %.1f s since the launch", on
                    ? "the title world is up: its image in the headset in the Legends red"
                    : "the Legends red is off (the title world is gone, or the image is "
                      "shown from the head)",
                SinceLaunch());
        }
        g_last = on ? 1 : 0;
    }
    return on;
}

}  // namespace tsv::titlebg
