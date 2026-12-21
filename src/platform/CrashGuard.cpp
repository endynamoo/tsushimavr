#include "platform/CrashGuard.h"
#include "core/SwitchFiles.h"

#include <windows.h>
#include <d3d12.h>
#include <dbghelp.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>

#include "common/Log.h"
#include "platform/CrashFormat.h"
#include "platform/ExitGuard.h"

namespace tsv::crash {
namespace {

using MiniDumpWriteDumpFn = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
                                          PMINIDUMP_EXCEPTION_INFORMATION,
                                          PMINIDUMP_USER_STREAM_INFORMATION,
                                          PMINIDUMP_CALLBACK_INFORMATION);

std::wstring g_dir;
progress::Progress g_previous;
progress::Progress g_progress;
std::mutex g_progressMutex;
std::atomic<int> g_stageNow{0};  // g_progress.stage, for CurrentStage
bool g_safeMode = false;
bool g_overlaysOffOnce = false;  // after a crash in the driver's compiler (Install)
bool g_wantDred = false;
bool g_dredOn = false;
MiniDumpWriteDumpFn g_writeDump = nullptr;
DumpKind g_dumpKind = DumpKind::Indirect;  // crash_dump.txt
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;
void* g_vectored = nullptr;
std::atomic<bool> g_inFilter{false};
std::atomic<bool> g_firstChanceReported{false};
std::atomic<void*> g_reportedAddress{nullptr};

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string ReadText(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    return file ? std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>())
                : std::string{};
}

// Not under the lock: the crash path may find it held.
void WriteProgressUnlocked() {
    if (g_dir.empty()) {
        return;
    }
    const std::string text = progress::Text(g_progress);
    HANDLE file = CreateFileW((g_dir + progress::kProgressFile).c_str(), GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    FlushFileBuffers(file);
    CloseHandle(file);
}

// --- The report ------------------------------------------------------------------------

struct Report {
    char text[16384];
    size_t used = 0;

    void Line(_Printf_format_string_ const char* format, ...) {
        if (used + 2 >= sizeof(text)) {
            return;
        }
        SYSTEMTIME st{};
        GetLocalTime(&st);
        int n = std::snprintf(text + used, sizeof(text) - used, "[%02u:%02u:%02u.%03u] ", st.wHour,
                              st.wMinute, st.wSecond, st.wMilliseconds);
        if (n > 0) used += static_cast<size_t>(n);
        va_list args;
        va_start(args, format);
        n = std::vsnprintf(text + used, sizeof(text) - used, format, args);
        va_end(args);
        if (n > 0) used += static_cast<size_t>(n);
        if (used > sizeof(text) - 2) used = sizeof(text) - 2;
        text[used++] = '\n';
        text[used] = '\0';
    }
};

// "module+0x1234" for an address in this process.
void Locate(uint64_t address, char* out, size_t size) {
    HMODULE module = nullptr;
    char path[MAX_PATH] = {};
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(address), &module) &&
        module) {
        GetModuleFileNameA(module, path, MAX_PATH);
    }
    Where(out, size, path, reinterpret_cast<uint64_t>(module), address);
}

bool Readable(uint64_t address, size_t size) {
    MEMORY_BASIC_INFORMATION info{};
    if (!address || VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) != sizeof(info)) {
        return false;
    }
    const uint64_t end = reinterpret_cast<uint64_t>(info.BaseAddress) + info.RegionSize;
    return info.State == MEM_COMMIT && !(info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
           address + size <= end;
}

void Stack(Report& report, const CONTEXT& faulting) {
    CONTEXT context = faulting;
    char where[MAX_PATH + 32];
    for (int frame = 0; frame < 32 && context.Rip; ++frame) {
        Locate(context.Rip, where, sizeof(where));
        report.Line("crash:   #%02d %s", frame, where);
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr);
        if (!function) {
            // A leaf function: the return address is on top of the stack.
            if (!Readable(context.Rsp, 8)) break;
            context.Rip = *reinterpret_cast<const DWORD64*>(context.Rsp);
            context.Rsp += 8;
        } else {
            void* handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context,
                             &handlerData, &establisher, nullptr);
        }
    }
}

// Reads `size` bytes at `address` (any address: the crashed thread's pointers). No C++ objects.
bool SafeRead(uint64_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The listener for the spawn crashes' site (CrashFormat.h DirectorRegister): the encounter the
// director walked, and both its roster lists, each entry with its vtable (as offsets in the exe).
void ListenDirector(Report& report, const CONTEXT& c) {
    const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
    const int which = DirectorRegister(c.Rip - base);
    if (!which) return;
    const uint64_t director = which == 1 ? c.R13 : c.R14;
    uint64_t encounter = 0;
    SafeRead(director + kDirectorEncounter, &encounter, sizeof(encounter));
    report.Line("crash: listener: the encounter director %016llX, its encounter %016llX (the walk at "
                "rsi %016llX, end rbp %016llX)",
                static_cast<unsigned long long>(director), static_cast<unsigned long long>(encounter),
                static_cast<unsigned long long>(c.Rsi), static_cast<unsigned long long>(c.Rbp));
    for (const auto& l : kEncounterLists) {
        uint64_t list = 0;
        int32_t count = -1;
        SafeRead(encounter + l[0], &list, sizeof(list));
        SafeRead(encounter + l[1], &count, sizeof(count));
        char line[1400];
        size_t at = static_cast<size_t>(std::snprintf(line, sizeof(line), "encounter +0x%llX: list %016llX, count %d:",
                                                      static_cast<unsigned long long>(l[0]),
                                                      static_cast<unsigned long long>(list), count));
        for (int32_t i = 0; i < count && i < 24 && at < sizeof(line) - 64; ++i) {
            uint64_t entry = 0, vtable = 0;
            SafeRead(list + static_cast<uint64_t>(i) * 8, &entry, sizeof(entry));
            SafeRead(entry, &vtable, sizeof(vtable));
            const int w = std::snprintf(line + at, sizeof(line) - at, " [%d] %016llX (vtable +0x%llX)", i,
                                        static_cast<unsigned long long>(entry),
                                        static_cast<unsigned long long>(vtable > base ? vtable - base : 0));
            if (w < 0) break;
            at += static_cast<size_t>(w);
        }
        report.Line("crash: listener: %s", line);
    }
}

// Where the dump goes: D:\TsushimaVR-recordings\crash_dumps\ with the time in its name when
// that folder's parent is there (the last kKeptDumps kept), else the game folder as before.
std::wstring DumpPath() {
    const std::wstring archive = progress::kCrashDumpArchive;
    if (GetFileAttributesW(archive.c_str()) == INVALID_FILE_ATTRIBUTES) return g_dir + progress::kCrashDumpFile;
    const std::wstring dir = archive + progress::kCrashDumpSubfolder;
    CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char name[64];
    DumpName(name, sizeof(name), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    wchar_t wide[64] = {};
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, 64);
    return dir + L"\\" + wide;
}

// The oldest timestamped dumps beyond kKeptDumps go (their names sort by their time).
void KeepLastDumps() {
    const std::wstring dir = std::wstring(progress::kCrashDumpArchive) + progress::kCrashDumpSubfolder;
    static wchar_t names[64][MAX_PATH];
    int n = 0;
    WIN32_FIND_DATAW found{};
    HANDLE find = FindFirstFileW((dir + L"\\tsushimavr_crash_*.dmp").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (n < 64) wcsncpy_s(names[n++], found.cFileName, _TRUNCATE);
    } while (FindNextFileW(find, &found));
    FindClose(find);
    for (int i = 1; i < n; ++i) {  // a small insertion sort: no heap in the crash path
        for (int j = i; j > 0 && wcscmp(names[j - 1], names[j]) > 0; --j) {
            wchar_t tmp[MAX_PATH];
            wcscpy_s(tmp, names[j]);
            wcscpy_s(names[j], names[j - 1]);
            wcscpy_s(names[j - 1], tmp);
        }
    }
    const int drop = DumpsToDelete(n);
    for (int i = 0; i < drop; ++i) DeleteFileW((dir + L"\\" + names[i]).c_str());
}

void WriteDump(Report& report, EXCEPTION_POINTERS* pointers, DWORD threadId) {
    if (!g_writeDump || g_dir.empty()) {
        report.Line("crash: no minidump (dbghelp.dll was not loaded)");
        return;
    }
    const std::wstring path = DumpPath();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        report.Line("crash: the minidump could not be created (error %lu)", GetLastError());
        return;
    }
    MINIDUMP_EXCEPTION_INFORMATION exception{};
    exception.ThreadId = threadId;
    exception.ExceptionPointers = pointers;
    exception.ClientPointers = FALSE;
    const auto type = static_cast<MINIDUMP_TYPE>(DumpFlags(g_dumpKind));
    const BOOL ok = g_writeDump(GetCurrentProcess(), GetCurrentProcessId(), file, type,
                                &exception, nullptr, nullptr);
    CloseHandle(file);
    char narrow[MAX_PATH * 2] = {};
    WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);
    if (ok) {
        report.Line("crash: minidump written (%s): %s", DumpKindName(g_dumpKind), narrow);
        KeepLastDumps();
    } else {
        report.Line("crash: the minidump failed (error %lu)", GetLastError());
    }
}

struct Job {
    EXCEPTION_POINTERS* pointers = nullptr;
    DWORD threadId = 0;
    const char* how = "";
};

// On a thread of its own: the crashed one may have no stack left, and may hold the locks
// that this needs.
DWORD WINAPI ReportThread(void* parameter) {
    static Report report;  // 16 KB: not on any stack, and not on the heap
    report.used = 0;
    const Job& job = *static_cast<Job*>(parameter);
    const EXCEPTION_RECORD& record = *job.pointers->ExceptionRecord;
    const CONTEXT& context = *job.pointers->ContextRecord;
    const uint32_t code = record.ExceptionCode;

    char where[MAX_PATH + 32];
    Locate(reinterpret_cast<uint64_t>(record.ExceptionAddress), where, sizeof(where));
    const bool access = (code == 0xC0000005u || code == 0xC0000006u) && record.NumberParameters >= 2;
    char summary[MAX_PATH + 160];
    Summary(summary, sizeof(summary), code, where, access,
            access ? record.ExceptionInformation[0] : 0, access ? record.ExceptionInformation[1] : 0);

    report.Line("CRASH (%s): %s, thread %lu", job.how, summary, job.threadId);
    report.Line("crash: rip=%016llX rsp=%016llX rbp=%016llX", context.Rip, context.Rsp, context.Rbp);
    report.Line("crash: rax=%016llX rbx=%016llX rcx=%016llX rdx=%016llX", context.Rax, context.Rbx,
                context.Rcx, context.Rdx);
    report.Line("crash: rsi=%016llX rdi=%016llX r8=%016llX r9=%016llX", context.Rsi, context.Rdi,
                context.R8, context.R9);
    report.Line("crash: stack (module+offset; open tsushimavr_crash.dmp in a debugger for more):");
    Stack(report, context);
    ListenDirector(report, context);  // before the dump: the encounter and its lists, in the log
    WriteDump(report, job.pointers, job.threadId);
    report.Line("crash: please send this log, tsushimavr_crash.dmp and the launcher's report "
                "(System tab, Copy report)");
    LogRaw(report.text, report.used);

    g_progress.crashed = true;
    g_progress.crash = summary;
    WriteProgressUnlocked();
    return 0;
}

void ReportOnce(EXCEPTION_POINTERS* pointers, const char* how) {
    void* address = pointers->ExceptionRecord->ExceptionAddress;
    if (g_reportedAddress.exchange(address) == address) {
        return;  // the first-chance handler already reported this one
    }
    Job job;
    job.pointers = pointers;
    job.threadId = GetCurrentThreadId();
    job.how = how;
    if (HANDLE thread = CreateThread(nullptr, 256 * 1024, ReportThread, &job, 0, nullptr)) {
        WaitForSingleObject(thread, 15000);
        CloseHandle(thread);
    }
}

// The filter we replaced (the game's, +0x4401B0), under SEH: when it faults itself, the
// original exception goes on to Windows instead of the filter's own fault.
LONG CallNext(LPTOP_LEVEL_EXCEPTION_FILTER next, EXCEPTION_POINTERS* pointers) {
    __try {
        return next(pointers);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
}

// The game is closing (ExitGuard.h): one line, on this thread (no thread can start now), the
// progress says it closed, and the process ends as it was about to. The game's filter is not
// called: its systems are gone (it faulted at +0x409227 on every close, 2026-12-08).
[[noreturn]] void EndQuietly(EXCEPTION_POINTERS* pointers) {
    char line[MAX_PATH + 256] = "exit: an exception while the game was closing";
    if (pointers && pointers->ExceptionRecord) {
        const EXCEPTION_RECORD& record = *pointers->ExceptionRecord;
        char where[MAX_PATH + 32];
        Locate(reinterpret_cast<uint64_t>(record.ExceptionAddress), where, sizeof(where));
        std::snprintf(line, sizeof(line),
                      "exit: exception %08lX at %s while the game was closing (%s): the process "
                      "ends quietly\n",
                      record.ExceptionCode, where,
                      exitguard::ReasonName(exitguard::Global().Why()));
    }
    LogRaw(line, std::strlen(line));
    g_progress.exited = true;
    WriteProgressUnlocked();
    TerminateProcess(GetCurrentProcess(), 0);
    for (;;) {
        Sleep(INFINITE);
    }
}

LONG WINAPI Filter(EXCEPTION_POINTERS* pointers) {
    // The filter that we replaced may call back into ours (it took us as its previous).
    if (g_inFilter.exchange(true)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (exitguard::Decide(exitguard::Exiting()) == exitguard::FilterStep::EndQuietly) {
        EndQuietly(pointers);
    }
    if (pointers && pointers->ExceptionRecord) {
        ReportOnce(pointers, "unhandled");
    }
    const LPTOP_LEVEL_EXCEPTION_FILTER next = g_previousFilter;
    const LONG result =
        next && next != &Filter ? CallNext(next, pointers) : EXCEPTION_CONTINUE_SEARCH;
    g_inFilter.store(false);
    return result;
}

LONG CALLBACK Vectored(EXCEPTION_POINTERS* pointers) {
    if (!pointers || !pointers->ExceptionRecord ||
        !LogAtFirstChance(pointers->ExceptionRecord->ExceptionCode)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (!g_firstChanceReported.exchange(true)) {
        ReportOnce(pointers, "first chance");
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void LocalTime(char* out, size_t size) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::snprintf(out, size, "%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour,
                  st.wMinute, st.wSecond);
}

// Logs who owns a filter address, for Reassert.
void Owner(void* address, char* out, size_t size) {
    Locate(reinterpret_cast<uint64_t>(address), out, size);
}

std::string Narrow(const wchar_t* text) {
    std::string out;  // the mod's file names are ASCII
    for (; text && *text; ++text) out += static_cast<char>(*text);
    return out;
}

// A new file with this text; an existing one is kept as it is. True if it is there.
bool WriteNew(const std::wstring& path, const std::string& text) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return GetLastError() == ERROR_FILE_EXISTS;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(file);
    return ok && written == text.size();
}

// The last start crashed in the driver's shader compiler: leave out the overlay pipeline it
// was making, from now on, or else all of them for this start (core/LaunchProgress.h).
void PlanAfterCompilerCrash(const std::wstring& dir, const char* now) {
    const progress::CompilerCrashPlan plan = progress::PlanAfterCompilerCrash(g_previous);
    if (!plan.crashed) {
        return;
    }
    if (plan.switchOff) {
        const std::string file = Narrow(plan.switchOff->offFile);
        const std::string note =
            std::string("# Written by TsushimaVR on ") + now +
            ": the last start crashed in the NVIDIA driver's shader compiler\n# (" +
            g_previous.crash + ")\n# while the mod made its " + plan.switchOff->name +
            " pipeline. While this file is here, the mod does not make it.\n"
            "# Delete this file to try it again, for example after a driver update.\n";
        if (WriteNew(dir + plan.switchOff->offFile, note)) {
            Log("launch: the last start crashed in the NVIDIA driver's shader compiler "
                "(nvgpucomp64.dll) while the mod made its %s pipeline. The mod leaves it out "
                "from now on: %s is in the game folder (delete it to try again)",
                plan.switchOff->name, file.c_str());
            return;
        }
        Log("launch: %s could not be written (error %lu)", file.c_str(), GetLastError());
    }
    g_overlaysOffOnce = true;
    Log("launch: the last start crashed in the NVIDIA driver's shader compiler (nvgpucomp64.dll) "
        "while the mod made %s%s%s. This start makes none of the mod's overlay pipelines "
        "(highlight, sparks, gadget meshes, HUD, panel), only the blit that shows the game. If "
        "it crashes the "
        "same way again, the shaders were not the mod's overlays: see TsushimaVR-INSTALL.md, "
        "Troubleshooting",
        g_previous.pipeline.empty() ? "none of its pipelines" : "its ",
        g_previous.pipeline.c_str(), g_previous.pipeline.empty() ? "" : " pipeline");
}

}  // namespace

void Install(const std::wstring& dir) {
    g_dir = dir;
    bool found = false;
    g_previous = progress::Parse(ReadText(dir + progress::kProgressFile), &found);
    if (found) {
        Log("launch: the last start reached \"%s\"%s%s%s%s%s%s", progress::StageName(g_previous.stage),
            g_previous.exited ? ", closed normally" : ", did NOT close normally",
            g_previous.crashed ? ", crashed: " : "", g_previous.crash.c_str(),
            g_previous.safeMode ? " (safe mode)" : "",
            g_previous.pipeline.empty() ? "" : ", making the pipeline ",
            g_previous.pipeline.c_str());
    }
    g_safeMode = Exists(dir + progress::kSafeModeFile);
    g_dumpKind = Exists(dir + progress::kCrashDumpSwitch)
                     ? ParseDumpKind(ReadText(dir + progress::kCrashDumpSwitch).c_str())
                     : DumpKind::Indirect;
    g_wantDred = g_safeMode || switches::SwitchOn(dir, progress::kDredFile) || progress::WantDred(g_previous);
    if (g_safeMode) {
        Log("launch: SAFE MODE (safe_mode.txt): the overlays drawn by the mod (highlight, "
            "sparks, panel, body mesh) and the draw trace stay off");
    }

    char now[32];
    LocalTime(now, sizeof(now));
    PlanAfterCompilerCrash(dir, now);
    {
        std::lock_guard lock(g_progressMutex);
        g_progress = progress::Progress{};
        g_progress.started = now;
        g_progress.stage = progress::Stage::Started;
        g_progress.safeMode = g_safeMode;
        WriteProgressUnlocked();
    }

    if (HMODULE dbghelp = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        g_writeDump = reinterpret_cast<MiniDumpWriteDumpFn>(GetProcAddress(dbghelp, "MiniDumpWriteDump"));
    }
    g_vectored = AddVectoredExceptionHandler(1, &Vectored);
    g_previousFilter = SetUnhandledExceptionFilter(&Filter);
    char owner[MAX_PATH + 32] = "none";
    if (g_previousFilter) Owner(reinterpret_cast<void*>(g_previousFilter), owner, sizeof(owner));
    Log("crash: handler ready (minidump %s, %s, to %s; previous filter %s)", g_writeDump ? "on" : "OFF",
        DumpKindName(g_dumpKind),
        Exists(progress::kCrashDumpArchive) ? "D:\\TsushimaVR-recordings\\crash_dumps (the last 10)"
                                            : "the game folder",
        owner);
}

void Reassert() {
    const LPTOP_LEVEL_EXCEPTION_FILTER previous = SetUnhandledExceptionFilter(&Filter);
    if (previous == &Filter) {
        return;
    }
    char owner[MAX_PATH + 32] = "none";
    if (previous) Owner(reinterpret_cast<void*>(previous), owner, sizeof(owner));
    Log("crash: another unhandled-exception filter was set (%s): ours is on top again and "
        "calls it",
        owner);
    if (previous) g_previousFilter = previous;
}

const progress::Progress& Previous() {
    return g_previous;
}

std::string Started() {
    std::lock_guard lock(g_progressMutex);
    return g_progress.started;
}

void Mark(progress::Stage stage) {
    std::lock_guard lock(g_progressMutex);
    if (stage == g_progress.stage ||
        (stage != progress::Stage::Flat && stage < g_progress.stage)) {
        return;
    }
    g_progress.stage = stage;
    g_stageNow.store(static_cast<int>(stage), std::memory_order_relaxed);
    WriteProgressUnlocked();
    Log("launch: reached \"%s\"", progress::StageName(stage));
}

progress::Stage CurrentStage() {
    return static_cast<progress::Stage>(g_stageNow.load(std::memory_order_relaxed));
}

void MarkExited() {
    // At process exit other threads are gone, and one of them may have held the lock.
    const bool locked = g_progressMutex.try_lock();
    g_progress.exited = true;
    WriteProgressUnlocked();
    if (locked) g_progressMutex.unlock();
}

bool SafeMode() {
    return g_safeMode;
}

void BeginPipeline(const char* name) {
    std::lock_guard lock(g_progressMutex);
    if (g_progress.crashed) {
        return;  // the crash's record stays as it is
    }
    g_progress.pipeline = name ? name : "";
    WriteProgressUnlocked();
}

void EndPipeline(const char* name) {
    std::lock_guard lock(g_progressMutex);
    if (g_progress.crashed || !name || g_progress.pipeline != name) {
        return;
    }
    g_progress.pipeline.clear();
    WriteProgressUnlocked();
}

bool PipelineAllowed(const char* name) {
    const progress::OverlayPipeline* overlay = progress::FindOverlayPipeline(name ? name : "");
    if (!overlay) {
        return true;  // the blit, and the debug ones
    }
    std::string why;
    if (g_safeMode) {
        why = "safe mode";
    } else if (g_overlaysOffOnce) {
        why = "for this start, after a crash in the driver's shader compiler";
    } else if (switches::SwitchOn(g_dir, overlay->offFile)) {
        why = Narrow(overlay->offFile) + " is in the game folder";
    } else {
        return true;
    }
    Log("pipeline: %s is not made (%s)", overlay->name, why.c_str());
    return false;
}

bool WantDred() {
    return g_wantDred;
}

void EnableDred(HMODULE systemD3D12) {
    if (!g_wantDred || !systemD3D12) {
        return;
    }
    using GetDebugInterfaceFn = HRESULT(WINAPI*)(REFIID, void**);
    const auto get = reinterpret_cast<GetDebugInterfaceFn>(
        GetProcAddress(systemD3D12, "D3D12GetDebugInterface"));
    ID3D12DeviceRemovedExtendedDataSettings* settings = nullptr;
    const HRESULT hr = get ? get(IID_PPV_ARGS(&settings)) : E_NOINTERFACE;
    if (FAILED(hr) || !settings) {
        Log("gpu: D3D12 breadcrumbs (DRED) not available (0x%08X)", static_cast<unsigned>(hr));
        return;
    }
    settings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
    settings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
    settings->Release();
    g_dredOn = true;
    Log("gpu: D3D12 breadcrumbs (DRED) ON for this start (%s)",
        g_safeMode ? "safe mode" : "the last start failed, or dred.txt");
}

bool CheckDevice(ID3D12Device* device, HRESULT hr, const char* where) {
    if (!device) {
        return false;
    }
    const HRESULT reason = device->GetDeviceRemovedReason();
    if (!IsDeviceLost(static_cast<uint32_t>(hr)) && SUCCEEDED(reason)) {
        return false;
    }
    static std::atomic<bool> logged{false};
    if (logged.exchange(true)) {
        return true;
    }
    Log("gpu: DEVICE LOST at %s: hr=0x%08X (%s), removed reason=0x%08X (%s)", where,
        static_cast<unsigned>(hr), ResultName(static_cast<uint32_t>(hr)),
        static_cast<unsigned>(reason), ResultName(static_cast<uint32_t>(reason)));
    char summary[160];
    std::snprintf(summary, sizeof(summary), "GPU device lost at %s, reason 0x%08X (%s)", where,
                  static_cast<unsigned>(reason), ResultName(static_cast<uint32_t>(reason)));
    {
        const bool locked = g_progressMutex.try_lock();
        g_progress.crashed = true;
        g_progress.crash = summary;
        WriteProgressUnlocked();
        if (locked) g_progressMutex.unlock();
    }
    if (!g_dredOn) {
        Log("gpu: no breadcrumbs (DRED was off for this start; the next start turns it on)");
        return true;
    }
    ID3D12DeviceRemovedExtendedData* dred = nullptr;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dred))) || !dred) {
        Log("gpu: no breadcrumbs (no ID3D12DeviceRemovedExtendedData)");
        return true;
    }
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT crumbs{};
    if (SUCCEEDED(dred->GetAutoBreadcrumbsOutput(&crumbs))) {
        int shown = 0;
        for (const D3D12_AUTO_BREADCRUMB_NODE* node = crumbs.pHeadAutoBreadcrumbNode;
             node && shown < 12; node = node->pNext) {
            const UINT done = node->pLastBreadcrumbValue ? *node->pLastBreadcrumbValue : 0;
            if (done >= node->BreadcrumbCount) {
                continue;  // this list finished
            }
            ++shown;
            const int next = node->pCommandHistory ? static_cast<int>(node->pCommandHistory[done]) : -1;
            Log("gpu: breadcrumbs: queue \"%s\" list \"%s\": %u of %u done, stopped at %s",
                node->pCommandQueueDebugNameA ? node->pCommandQueueDebugNameA : "?",
                node->pCommandListDebugNameA ? node->pCommandListDebugNameA : "?", done,
                node->BreadcrumbCount, BreadcrumbName(next));
        }
        if (!shown) Log("gpu: breadcrumbs: every list finished");
    }
    D3D12_DRED_PAGE_FAULT_OUTPUT fault{};
    if (SUCCEEDED(dred->GetPageFaultAllocationOutput(&fault)) && fault.PageFaultVA) {
        Log("gpu: page fault at GPU address 0x%llX (%s)",
            static_cast<unsigned long long>(fault.PageFaultVA),
            fault.pHeadExistingAllocationNode ? "in a live allocation" :
            fault.pHeadRecentFreedAllocationNode ? "in a freed allocation" : "no allocation");
    }
    dred->Release();
    return true;
}

}  // namespace tsv::crash
