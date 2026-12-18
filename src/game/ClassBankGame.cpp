#include "game/ClassBankGame.h"

#include <windows.h>

#include <malloc.h>

#include <atomic>
#include <cstring>
#include <string>

#include "common/Log.h"
#include "game/ClassBank.h"
#include "game/GameSound.h"

// The class efforts' own bank (ClassBankGame.h, ClassBank.h).
namespace tsv::classbank {
namespace {

constexpr const char* kName = "classbank";
// The exe's own exports (Wwise 2019.2, bank v135): the game's bank handler calls the first at
// +0x5B3A7E, its unload handler the second at +0x5B3CBE.
constexpr const char* kLoadExport = "?LoadBankMemoryView@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXKAEAK@Z";
constexpr const char* kUnloadExport = "?UnloadBank@SoundEngine@AK@@YA?AW4AKRESULT@@KPEBX@Z";
constexpr uintptr_t kLoadRva = 0xF1FFB0, kUnloadRva = 0xF26FA0;  // build v1053.9.1110.1020 (logged if not)
constexpr int kAkSuccess = 1;

using LoadFn = int(__cdecl*)(const void* bank, unsigned long size, unsigned long* id);
using UnloadFn = int(__cdecl*)(unsigned long id, const void* bank);

enum class State : int { Idle, Loaded, Failed };

std::atomic<bool> g_want{false};
std::atomic<bool> g_loaded{false};
std::atomic<bool> g_worker{false};
// The worker's own.
State g_state = State::Idle;
void* g_bank = nullptr;  // our bank's bytes (16-aligned), Wwise's view while loaded
size_t g_bankSize = 0;
unsigned long g_bankId = 0;
LoadFn g_load = nullptr;
UnloadFn g_unload = nullptr;
bool g_resolved = false;

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Resolve() {
    if (g_resolved) return g_load && g_unload;
    g_resolved = true;
    HMODULE exe = GetModuleHandleW(nullptr);
    g_load = reinterpret_cast<LoadFn>(GetProcAddress(exe, kLoadExport));
    g_unload = reinterpret_cast<UnloadFn>(GetProcAddress(exe, kUnloadExport));
    const uintptr_t base = Base();
    const uintptr_t lr = g_load ? reinterpret_cast<uintptr_t>(g_load) - base : 0;
    const uintptr_t ur = g_unload ? reinterpret_cast<uintptr_t>(g_unload) - base : 0;
    Log("%s: Wwise's exports: LoadBankMemoryView +0x%llX%s, UnloadBank +0x%llX%s", kName,
        static_cast<unsigned long long>(lr), lr == kLoadRva ? " (the game's bank handler's)" : " (NOT this build's place)",
        static_cast<unsigned long long>(ur), ur == kUnloadRva ? " (the game's unload handler's)" : " (NOT this build's place)");
    return g_load && g_unload;
}

std::wstring GameDir() {
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir(path, n);
    const size_t slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : dir.substr(0, slash + 1);
}

int SafeLoad(const void* bank, size_t size, unsigned long* id) {
    __try {
        return g_load(bank, static_cast<unsigned long>(size), id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int SafeUnload(unsigned long id, const void* bank) {
    __try {
        return g_unload(id, bank);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void LoadNow() {
    const ULONGLONG t0 = GetTickCount64();
    if (!Resolve()) {
        g_state = State::Failed;
        Log("%s: REFUSED: Wwise's LoadBankMemoryView / UnloadBank exports are not in the exe: nothing loaded", kName);
        return;
    }
    std::wstring file = GameDir();
    for (const char* c = kArchive; *c; ++c) file += static_cast<wchar_t>(*c);
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        g_state = State::Failed;
        Log("%s: REFUSED: %s is not readable (error %lu): nothing loaded", kName, kArchive, GetLastError());
        return;
    }
    auto read = [h](uint64_t offset, void* dst, size_t n) {
        LARGE_INTEGER at;
        at.QuadPart = static_cast<LONGLONG>(offset);
        if (!SetFilePointerEx(h, at, nullptr, FILE_BEGIN)) return false;
        uint8_t* p = static_cast<uint8_t*>(dst);
        while (n) {
            const DWORD want = n > (1u << 30) ? (1u << 30) : static_cast<DWORD>(n);
            DWORD got = 0;
            if (!ReadFile(h, p, want, &got, nullptr) || got == 0) return false;
            p += got;
            n -= got;
        }
        return true;
    };
    Report r = Make(read);
    CloseHandle(h);
    const ULONGLONG built = GetTickCount64();
    if (!r.ok) {
        g_state = State::Failed;
        Log("%s: REFUSED, nothing handed to Wwise: %s (the archive %s; the package entry #%u at %llu, %llu bytes)", kName,
            r.why, kArchive, r.entryIndex, static_cast<unsigned long long>(r.entryOffset),
            static_cast<unsigned long long>(r.entrySize));
        return;
    }
    const char* why = "";
    if (!Verify(r.bank.bytes, r.bank.objects, r.bank.media, &why)) {
        g_state = State::Failed;
        Log("%s: REFUSED, nothing handed to Wwise: the built bank does not check (%s)", kName, why);
        return;
    }
    Log("%s: built from %s: the package entry #%u (%llu bytes at %llu); the media bank 0x%08X (%u bytes at +%llu, %u "
        "media listed) and the structure bank 0x%08X (%u bytes at +%llu, %u objects); %u archive chunks decoded; our "
        "bank 0x%08X: %zu bytes, %d objects, %d media (%u bytes), in %llu ms",
        kName, kArchive, r.entryIndex, static_cast<unsigned long long>(r.entrySize),
        static_cast<unsigned long long>(r.entryOffset), kMediaBank, r.mediaBankSize,
        static_cast<unsigned long long>(r.mediaBankAt), r.mediaListed, kStructBank, r.structBankSize,
        static_cast<unsigned long long>(r.structBankAt), r.structObjects, r.chunksDecoded, kOurBank,
        r.bank.bytes.size(), r.bank.objects, r.bank.media, r.bank.mediaBytes,
        static_cast<unsigned long long>(built - t0));
    void* mem = _aligned_malloc(r.bank.bytes.size(), 16);
    if (!mem) {
        g_state = State::Failed;
        Log("%s: REFUSED: no memory for the bank (%zu bytes)", kName, r.bank.bytes.size());
        return;
    }
    std::memcpy(mem, r.bank.bytes.data(), r.bank.bytes.size());
    if (!gamesound::AudioUp()) {
        _aligned_free(mem);
        g_state = State::Idle;  // tried again when the sound engine is up
        Log("%s: the sound engine is not up yet: tried again", kName);
        return;
    }
    unsigned long id = 0;
    const int result = SafeLoad(mem, r.bank.bytes.size(), &id);
    if (result != kAkSuccess || id != kOurBank) {
        // A view Wwise refused is not held by it; an exception leaves it unknown: the bytes are kept.
        if (result != -1) _aligned_free(mem);
        g_state = State::Failed;
        Log("%s: Wwise REFUSED our bank: LoadBankMemoryView gave %d%s (bank id 0x%08lX); the class efforts stay silent",
            kName, result, result == -1 ? " (an exception: the bytes are kept)" : "", id);
        return;
    }
    g_bank = mem;
    g_bankSize = r.bank.bytes.size();
    g_bankId = id;
    g_state = State::Loaded;
    g_loaded.store(true, std::memory_order_release);
    Log("%s: LOADED: Wwise took our bank 0x%08lX (%zu bytes; result %d) in %llu ms: the class effort 0x0F446139 can "
        "play (hero_player and hero_legends_archetype are set before each post)",
        kName, id, g_bankSize, result, static_cast<unsigned long long>(GetTickCount64() - t0));
}

void UnloadNow(const char* why) {
    g_loaded.store(false, std::memory_order_release);
    Sleep(50);  // a post already on its way finds the event or not: Wwise answers either
    const int result = SafeUnload(g_bankId, g_bank);
    if (result == kAkSuccess) {
        _aligned_free(g_bank);
        Log("%s: UNLOADED our bank 0x%08lX (%s): its %zu bytes freed", kName, g_bankId, why, g_bankSize);
    } else {
        Log("%s: UnloadBank of 0x%08lX gave %d (%s): its %zu bytes are KEPT (Wwise may still read them)", kName, g_bankId,
            result, why, g_bankSize);
    }
    g_bank = nullptr;
    g_bankSize = 0;
    g_bankId = 0;
    g_state = State::Idle;
}

DWORD WINAPI Worker(void*) {
    for (;;) {
        const bool want = g_want.load(std::memory_order_relaxed);
        if (want && g_state == State::Idle) {
            if (gamesound::AudioUp()) LoadNow();
        } else if (!want && g_state == State::Loaded) {
            UnloadNow("no longer wanted: the word, the class or the mode");
        } else if (!want && g_state == State::Failed) {
            g_state = State::Idle;
        }
        Sleep(100);
    }
}

}  // namespace

void Want(bool want) {
    if (g_want.exchange(want, std::memory_order_relaxed) != want) {
        Log("%s: our bank %s", kName, want ? "WANTED: the worker builds and loads it" : "not wanted: unloaded if loaded");
    }
    if (want && !g_worker.exchange(true)) {
        if (HANDLE t = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) {
            CloseHandle(t);
        } else {
            g_worker = false;
            Log("%s: its worker thread could not start: nothing loaded", kName);
        }
    }
}

bool Loaded() { return g_loaded.load(std::memory_order_acquire); }

void Remove() {
    if (Loaded()) Log("%s: the mod is unloading with our bank in Wwise (left to the process's end)", kName);
}

}  // namespace tsv::classbank
