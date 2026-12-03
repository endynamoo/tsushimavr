#include "common/Log.h"

#include <share.h>

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

namespace tsv {
namespace {

std::mutex g_mutex;
FILE* g_file = nullptr;
std::wstring g_path;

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
}

void LogClose() {
    std::lock_guard lock(g_mutex);
    if (g_file) {
        std::fclose(g_file);
        g_file = nullptr;
    }
}

void Log(const char* fmt, ...) {
    char line[2048];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);

    SYSTEMTIME st{};
    GetLocalTime(&st);

    std::lock_guard lock(g_mutex);
    if (!g_file) {
        return;
    }
    std::fprintf(g_file, "[%02u:%02u:%02u.%03u] %s\n", st.wHour, st.wMinute, st.wSecond,
                 st.wMilliseconds, line);
    std::fflush(g_file);
    OutputDebugStringA(line);
    OutputDebugStringA("\n");
}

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
    // The log is a text-mode file: its lines end in \r\n.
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
    CloseHandle(file);
}

void LogFlush() {
    std::lock_guard lock(g_mutex);
    if (g_file) {
        std::fflush(g_file);
    }
}

}  // namespace tsv
