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

    // Share the log with readers so the probe can be watched while the game runs.
    char narrow[MAX_PATH * 4]{};
    WideCharToMultiByte(CP_UTF8, 0, g_path.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);

    std::lock_guard lock(g_mutex);
    g_file = _fsopen(narrow, "w", _SH_DENYNO);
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

void LogFlush() {
    std::lock_guard lock(g_mutex);
    if (g_file) {
        std::fflush(g_file);
    }
}

}  // namespace tsv
