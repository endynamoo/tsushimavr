#include "common/Log.h"

#include <share.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

#include "core/PerfMeter.h"  // perf/game-thread

namespace tsv {
namespace {

std::mutex g_mutex;  // the file (g_file); held while writing to it
FILE* g_file = nullptr;
std::wstring g_path;

// The lines not written yet. Log only appends here, under a lock of its own held for a copy,
// never for the disk: the game's and the XR thread's lines no longer wait on a write and a
// flush (2026-12-09: the sound probe's ~175 lines a second, each flushed under one mutex). A
// writer thread drains it at once; LogFlush, LogClose and LogRaw (the crash and the exit) drain
// it on their own thread.
std::mutex g_pendingMutex;
std::string g_pending;
size_t g_droppedLines = 0;                    // under g_pendingMutex
constexpr size_t kMostPending = 4u << 20;      // past this, lines are counted, not kept
HANDLE g_wake = nullptr;                       // set when lines are waiting
std::atomic<unsigned long long> g_lastLogTick{0};  // the newest line's GetTickCount64
std::atomic<bool> g_writerRunning{false};      // set by the writer thread itself

// Takes the waiting lines (with a note of any dropped).
std::string TakePending() {
    std::string out;
    std::lock_guard lock(g_pendingMutex);
    out.swap(g_pending);
    if (g_droppedLines) {
        char note[96];
        std::snprintf(note, sizeof(note), "[log] %zu line(s) dropped: the log fell behind\n",
                      g_droppedLines);
        out += note;
        g_droppedLines = 0;
    }
    return out;
}

// Writes what waits to the file; the caller holds g_mutex.
void DrainLocked() {
    const std::string text = TakePending();
    if (text.empty() || !g_file) {
        return;
    }
    std::fwrite(text.data(), 1, text.size(), g_file);
    std::fflush(g_file);
    OutputDebugStringA(text.c_str());
}

DWORD WINAPI WriterThread(void*) {
    g_writerRunning.store(true, std::memory_order_release);
    for (;;) {
        WaitForSingleObject(g_wake, 250);
        Sleep(5);  // a few more lines in one write
        std::lock_guard lock(g_mutex);
        DrainLocked();
    }
}

// Steam starts the game twice (the first process exits with "Restarting"), so a
// single truncated log loses every previous session, crashes included.
constexpr int kLogHistory = 10;

std::wstring HistoryPath(const std::wstring& dir, int index) {
    return dir + L"tsushimavr." + std::to_wstring(index) + L".log";
}

// tsushimavr.log -> .1.log -> .2.log ... Returns false when the current log could
// not be moved, in which case the caller appends instead of truncating it.
bool RotateLogs(const std::wstring& dir, const std::wstring& current) {
    if (GetFileAttributesW(current.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return true;
    }
    for (int i = kLogHistory - 1; i >= 1; --i) {
        MoveFileExW(HistoryPath(dir, i).c_str(), HistoryPath(dir, i + 1).c_str(),
                    MOVEFILE_REPLACE_EXISTING);
    }
    return MoveFileExW(current.c_str(), HistoryPath(dir, 1).c_str(),
                       MOVEFILE_REPLACE_EXISTING) != FALSE;
}

}  // namespace

void LogInit(HMODULE self) {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring dir(path);
    const auto slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        dir.resize(slash + 1);
    }
    g_path = dir + L"tsushimavr.log";
    const bool rotated = RotateLogs(dir, g_path);

    // Share the log with readers so the probe can be watched while the game runs.
    char narrow[MAX_PATH * 4]{};
    WideCharToMultiByte(CP_UTF8, 0, g_path.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);

    std::lock_guard lock(g_mutex);
    // Always appending: the crash handler writes its lines at the end through its own handle
    // (LogRaw), and a "w" stream kept its own position and wrote over them (a tester's log,
    // 2026-12-03: the crash's first 19 frames lost). A rotated log is emptied first.
    if (rotated) {
        if (FILE* fresh = _fsopen(narrow, "w", _SH_DENYNO)) {
            std::fclose(fresh);
        }
    }
    g_file = _fsopen(narrow, "a", _SH_DENYNO);
    if (g_file) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        std::fprintf(g_file,
                     "TsushimaVR probe\n"
                     "started %04u-%02u-%02u %02u:%02u:%02u\n"
                     "------------------------------------------------------------\n",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::fflush(g_file);
    }
    if (!g_wake) {
        g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        // Runs once the loader lets it (LogInit may be called from DllMain); until then Log
        // writes its lines itself.
        if (g_wake) {
            if (HANDLE thread = CreateThread(nullptr, 64 * 1024, WriterThread, nullptr, 0,
                                             nullptr)) {
                CloseHandle(thread);
            }
        }
    }
}

void LogClose() {
    std::lock_guard lock(g_mutex);
    DrainLocked();
    if (g_file) {
        std::fclose(g_file);
        g_file = nullptr;
    }
}

void Log(const char* fmt, ...) {
    TSV_PERF("log: lines formatted and queued");  // perf/game-thread
    char line[2048];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);

    SYSTEMTIME st{};
    GetLocalTime(&st);
    g_lastLogTick.store(GetTickCount64(), std::memory_order_relaxed);

    char stamped[2048 + 32];
    const int length = std::snprintf(stamped, sizeof(stamped), "[%02u:%02u:%02u.%03u] %s\n",
                                     st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, line);
    if (length <= 0) {
        return;
    }
    {
        std::lock_guard lock(g_pendingMutex);
        if (g_pending.size() < kMostPending) {
            g_pending.append(stamped, static_cast<size_t>(length) < sizeof(stamped)
                                          ? static_cast<size_t>(length)
                                          : sizeof(stamped) - 1);
        } else {
            ++g_droppedLines;
        }
    }
    if (g_writerRunning.load(std::memory_order_acquire)) {
        SetEvent(g_wake);
        return;
    }
    // No writer yet (the loader still holds it, or it could not start): written here.
    std::lock_guard lock(g_mutex);
    DrainLocked();
}

namespace {

// Appends to a text-mode file through a raw handle: its lines end in \r\n. No allocation.
void WriteRaw(HANDLE file, const char* text, size_t length) {
    char line[1024];
    size_t used = 0;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] == '\n') {
            line[used++] = '\r';
        }
        line[used++] = text[i];
        if (used + 2 >= sizeof(line) || i + 1 == length) {
            DWORD written = 0;
            WriteFile(file, line, static_cast<DWORD>(used), &written, nullptr);
            used = 0;
        }
    }
}

}  // namespace

void LogRaw(const char* text, size_t length) {
    if (g_path.empty() || !text || !length) {
        return;
    }
    HANDLE file = CreateFileW(g_path.c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    // The lines still waiting go first, if their lock is free (the crashed thread may hold
    // it). Nothing is allocated here: the crashed thread may hold the heap's lock too.
    if (g_pendingMutex.try_lock()) {
        if (!g_pending.empty()) {
            WriteRaw(file, g_pending.data(), g_pending.size());
            g_pending.clear();
        }
        g_pendingMutex.unlock();
    }
    WriteRaw(file, text, length);
    CloseHandle(file);
}

unsigned long long LogLastTick() {
    return g_lastLogTick.load(std::memory_order_relaxed);
}

void LogFlush() {
    std::lock_guard lock(g_mutex);
    DrainLocked();
    if (g_file) {
        std::fflush(g_file);
    }
}

}  // namespace tsv
