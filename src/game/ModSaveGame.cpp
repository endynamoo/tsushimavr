#include "game/ModSaveGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>
#include <shlobj.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::modsave {
namespace {

// --- NxSave's root (docs/MOD-SAVE.md, "How the game finds its save folder") ----------------
//
// +0x472A90 builds the save root once, at the save system's start (+0x472E50, "Failed to
// initialize save system."): into a MAX_PATH buffer at [rsp + 0x70] it puts the platform's
// folder (Documents\Ghost of Tsushima DIRECTOR'S CUT\, made at +0x427730 from
// SHGetFolderPathW(CSIDL_PERSONAL) and the exe's product name) and "%llu\" with the Steam id
// (+0x471A30); without Steam, "%ls\" with the Epic account, or "Saves\". All three ways meet
// at +0x472C47, where SHCreateDirectory (shell32 #165) makes the folder; +0x472D51 then copies
// the buffer into NxSave's root string (NxSave + 0x10), which every save, load, list and
// delete builds its paths from. The hook sits at +0x472C47 (lea rdx, [rsp + 0x70]): the
// buffer is complete there, and what is written into it is what the game makes and keeps.
constexpr uintptr_t kRootDone = 0x472C47;
constexpr uint8_t kRootDoneCode[] = {0x48, 0x8D, 0x54, 0x24, 0x70, 0x33, 0xC9, 0xFF, 0x15, 0xAC, 0x9E, 0xC8,
                                     0x00, 0x85, 0xC0, 0x79, 0x3B, 0xFF, 0x15, 0xD2, 0x97, 0xC8, 0x00, 0x3D};
// The Steam way: mov r8, rax (the id); lea rdx, "%llu\"; lea rcx, [rsp + 0x50]; call +0x471A30.
constexpr uintptr_t kSteamId = 0x472B06;
constexpr uint8_t kSteamIdCode[] = {0x4C, 0x8B, 0xC0, 0x48, 0x8D, 0x15, 0x70, 0x51, 0xCA, 0x00, 0x48,
                                    0x8D, 0x4C, 0x24, 0x50, 0xE8, 0x16, 0xEF, 0xFF, 0xFF, 0x84, 0xC0};
// The copy into the root string: lea rcx, [rsp + 0x70]; or rax, -1; ...
constexpr uintptr_t kRootCopy = 0x472D51;
constexpr uint8_t kRootCopyCode[] = {0x48, 0x8D, 0x4C, 0x24, 0x70, 0x48, 0xC7, 0xC0,
                                     0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x1F, 0x00, 0x48};
constexpr uintptr_t kBufferAt = 0x70;  // [rsp + 0x70]
constexpr size_t kBufferChars = 0x104;  // MAX_PATH

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool CopyFrom(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CopyTo(uintptr_t to, const void* from, size_t bytes) {
    if (to < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(to), from, bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t rva, const uint8_t* bytes, size_t n) {
    uint8_t now[64] = {};
    return n <= sizeof(now) && CopyFrom(Base() + rva, now, n) && std::memcmp(now, bytes, n) == 0;
}

std::wstring OriginalBase() {
    // The game's own call (+0x427ADB): SHGetFolderPathW(CSIDL_PERSONAL), OneDrive's Documents
    // when OneDrive moved it.
    wchar_t docs[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs)) || !docs[0]) return {};
    return WithSlash(docs) + kGameFolderName + L"\\";
}

std::string ReadAll(const std::wstring& path, bool* exists) {
    std::ifstream file(path, std::ios::binary);
    *exists = static_cast<bool>(file);
    return file ? std::string(std::istreambuf_iterator<char>(file), {}) : std::string();
}

std::mutex g_mutex;  // the state below
std::wstring g_dir;
std::wstring g_originalBase, g_modBase;
Settings g_settings;
bool g_hooked = false;
Where g_active = Where::Original;
std::wstring g_player;     // the player's folder in use
std::wstring g_lastRoot;   // the last root the game built (logged once each)
FirstRun g_firstRun = FirstRun::Existing;
safetyhook::MidHook g_hook;

void OnRootDone(SafetyHookContext& ctx) {
    const uintptr_t buffer = static_cast<uintptr_t>(ctx.rsp) + kBufferAt;
    wchar_t text[kBufferChars + 1] = {};
    if (!CopyFrom(buffer, text, kBufferChars * sizeof(wchar_t))) return;
    text[kBufferChars] = 0;
    const std::wstring root = text;

    std::lock_guard lock(g_mutex);
    const bool again = root == g_lastRoot;
    g_lastRoot = root;
    std::wstring moved, player;
    if (!Redirect(root, g_originalBase, g_modBase, &moved, &player)) {
        g_active = Where::Original;
        g_player = WithSlash(root);
        if (!again) {
            Log("modsave: the game's save root is %ls: not the player's folder in %ls (no Steam?): left as "
                "the game has it; the saves stay in the game's own folder",
                root.c_str(), g_originalBase.c_str());
        }
        return;
    }
    if (moved.size() + 1 > kBufferChars) {
        g_active = Where::Original;
        g_player = WithSlash(root);
        if (!again) {
            Log("modsave: the mod's save folder %ls is longer than the game's MAX_PATH buffer (%zu > %zu): "
                "NOT moved; the saves stay in %ls",
                moved.c_str(), moved.size() + 1, kBufferChars, root.c_str());
        }
        return;
    }
    // The first run: the original folder only read, the mod's never written over.
    const CopyResult copy = FirstRunCopy(WithSlash(root), moved, g_settings.start);
    if (!copy.folderMade) {
        g_active = Where::Original;
        g_player = WithSlash(root);
        Log("modsave: could not make %ls (the game folder not writable?): NOT moved; the saves stay in %ls",
            moved.c_str(), root.c_str());
        return;
    }
    if (!CopyTo(buffer, moved.c_str(), (moved.size() + 1) * sizeof(wchar_t))) {
        g_active = Where::Original;
        g_player = WithSlash(root);
        Log("modsave: could not write the game's save root: NOT moved; the saves stay in %ls", root.c_str());
        return;
    }
    g_active = Where::Mod;
    g_player = moved;
    if (!again || copy.copied || copy.failed) {
        g_firstRun = copy.firstRun;
        Log("modsave: the game's save root %ls moved to %ls (player %ls; save.txt: %s). First run: %s%s",
            root.c_str(), moved.c_str(), player.c_str(), ChoiceName(ChoiceOf(g_settings)), FirstRunName(copy.firstRun),
            copy.firstRun == FirstRun::Existing ? " (the mod folder has saves: played as it is, nothing copied)"
            : copy.firstRun == FirstRun::Carry  ? " (the original saves copied in; the originals only read)"
            : copy.firstRun == FirstRun::Fresh  ? " (a new game: only user.sav, the options, copied in)"
                                                : " (the original folder has no saves: a new game)");
        if (copy.firstRun != FirstRun::Existing) {
            Log("modsave: copy: %d files copied, %d kept (already there, not written over), %d failed", copy.copied,
                copy.kept, copy.failed);
        }
        if (copy.firstRun == FirstRun::Fresh || copy.firstRun == FirstRun::Nothing) {
            // The owner wants "fresh" to skip the intro into the open world: a queued task,
            // which reads StartedFresh(). Until then the game starts its own new game.
            Log("modsave: fresh start: the title offers New Game; the intro skip into the open world is not in "
                "yet (StartedFresh() is the hook for it)");
        }
    }
}

}  // namespace

void Install(const std::wstring& dir) {
    std::lock_guard lock(g_mutex);
    if (g_hooked) return;
    g_dir = WithSlash(dir);
    bool exists = false;
    const std::string text = ReadAll(g_dir + kSaveFile, &exists);
    g_settings = Parse(text);
    g_originalBase = OriginalBase();
    g_modBase = g_dir + kFolderName + L"\\";
    const char* source = exists ? (text.find_first_not_of(" \t\r\n") == std::string::npos ? " (save.txt, empty: the default)"
                                                                                           : " (save.txt)")
                                : " (no save.txt: the default)";
    if (g_settings.where == Where::Original) {
        Log("modsave: the game's own save folder%s: %ls; the mod's %ls is not used", source, g_originalBase.c_str(),
            g_modBase.c_str());
        return;
    }
    const bool root = Same(kRootDone, kRootDoneCode, sizeof(kRootDoneCode));
    const bool steam = Same(kSteamId, kSteamIdCode, sizeof(kSteamIdCode));
    const bool copy = Same(kRootCopy, kRootCopyCode, sizeof(kRootCopyCode));
    if (!root || !steam || !copy || g_originalBase.empty()) {
        Log("modsave: NOT available: NxSave's root +0x%X %s, the Steam id +0x%X %s, the root's copy +0x%X %s, "
            "Documents %s (another game build?); the saves stay in the game's own folder",
            static_cast<unsigned>(kRootDone), root ? "matches" : "DIFFERS", static_cast<unsigned>(kSteamId),
            steam ? "matches" : "DIFFERS", static_cast<unsigned>(kRootCopy), copy ? "matches" : "DIFFERS",
            g_originalBase.empty() ? "NOT known" : "known");
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kRootDone), TSV_PERF_MID(OnRootDone, "ModSaveGame: OnRootDone"));
    g_hooked = static_cast<bool>(g_hook);
    Log("modsave: the mod's save folder%s: %ls (%s: %s); the game's own %ls is only read. Hook %s; "
        "waiting for the game's save system",
        source, g_modBase.c_str(), ChoiceName(ChoiceOf(g_settings)),
        g_settings.start == Start::Fresh ? "empty the first time: a new game" : "the original saves copied in the first time",
        g_originalBase.c_str(), g_hooked ? "in" : "FAILED: the saves stay in the game's own folder");
    if (g_settings.unknown) Log("modsave: save.txt: %d words not understood", g_settings.unknown);
}

Where ActiveWhere() {
    std::lock_guard lock(g_mutex);
    return g_active;
}

std::wstring SavesBase() {
    std::lock_guard lock(g_mutex);
    if (g_active == Where::Mod) return g_modBase;
    // Not built yet: the one the hook will move it to.
    if (g_hooked && g_lastRoot.empty()) return g_modBase;
    return g_originalBase.empty() ? OriginalBase() : g_originalBase;
}

std::wstring PlayerFolder() {
    std::lock_guard lock(g_mutex);
    return g_player;
}

FirstRun FirstRunDone() {
    std::lock_guard lock(g_mutex);
    return g_firstRun;
}

bool StartedFresh() {
    std::lock_guard lock(g_mutex);
    return g_active == Where::Mod && (g_firstRun == FirstRun::Fresh || g_firstRun == FirstRun::Nothing);
}

Choice LaunchChoice() {
    std::lock_guard lock(g_mutex);
    return ChoiceOf(g_settings);
}

Choice CurrentChoice() {
    std::wstring dir;
    {
        std::lock_guard lock(g_mutex);
        dir = g_dir;
    }
    bool exists = false;
    return ChoiceOf(Parse(ReadAll(dir + kSaveFile, &exists)));
}

bool ChooseSave(Choice choice) {
    std::wstring dir;
    {
        std::lock_guard lock(g_mutex);
        dir = g_dir;
    }
    if (dir.empty()) return false;
    std::ofstream out(dir + kSaveFile, std::ios::binary | std::ios::trunc);
    out << ChoiceText(choice);
    const bool ok = static_cast<bool>(out);
    Log("modsave: save.txt set to %s%s (the next start of the game)", ChoiceName(choice), ok ? "" : ": FAILED to write");
    return ok;
}

}  // namespace tsv::modsave
