#pragma once

// What the crash handler (CrashGuard.cpp) decides and writes, without Windows calls, so that
// diagnostics_selftest can check it. Everything writes into a caller's buffer: the heap may
// be what is broken when these run.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace tsv::crash {

// Exceptions that end the process when nothing handles them. Others (C++ exceptions,
// debugger messages, thread names, guard pages, single steps) are never reported.
inline bool IsFatalCode(uint32_t code) {
    switch (code) {
        case 0xC0000005u:  // access violation
        case 0xC0000006u:  // in-page error
        case 0xC000001Du:  // illegal instruction
        case 0xC0000025u:  // noncontinuable exception
        case 0xC000008Cu:  // array bounds exceeded
        case 0xC0000094u:  // integer divide by zero
        case 0xC0000095u:  // integer overflow
        case 0xC0000096u:  // privileged instruction
        case 0xC00000FDu:  // stack overflow
        case 0xC0000374u:  // heap corruption
        case 0xC0000409u:  // stack buffer overrun (fail fast)
        case 0xC0000420u:  // assertion failure
        case 0x80000002u:  // datatype misalignment
            return true;
        default:
            return false;
    }
}

// The only ones the first-chance handler reports at once: nothing catches them on purpose,
// and the process often ends before an unhandled-exception filter can run. Access
// violations are left to the filter: the mod and the game read memory under __try.
inline bool LogAtFirstChance(uint32_t code) {
    return code == 0xC00000FDu || code == 0xC0000374u || code == 0xC0000409u;
}

inline const char* CodeName(uint32_t code) {
    switch (code) {
        case 0xC0000005u: return "access violation";
        case 0xC0000006u: return "in-page error";
        case 0xC000001Du: return "illegal instruction";
        case 0xC0000025u: return "noncontinuable exception";
        case 0xC000008Cu: return "array bounds exceeded";
        case 0xC0000094u: return "integer divide by zero";
        case 0xC0000095u: return "integer overflow";
        case 0xC0000096u: return "privileged instruction";
        case 0xC00000FDu: return "stack overflow";
        case 0xC0000374u: return "heap corruption";
        case 0xC0000409u: return "stack buffer overrun";
        case 0xC0000420u: return "assertion failure";
        case 0x80000002u: return "datatype misalignment";
        case 0xE06D7363u: return "C++ exception";
        default: return "exception";
    }
}

// "C:\\Windows\\System32\\d3d12.dll" -> "d3d12.dll" (a pointer into the path).
inline const char* BaseName(const char* path) {
    const char* name = path;
    for (const char* c = path; *c; ++c) {
        if (*c == '\\' || *c == '/') name = c + 1;
    }
    return name;
}

// One stack frame or address: "module+0x1234", or the bare address outside any module.
inline void Where(char* out, size_t size, const char* module, uint64_t base, uint64_t address) {
    if (!module || !*module || address < base) {
        std::snprintf(out, size, "0x%llX", static_cast<unsigned long long>(address));
        return;
    }
    std::snprintf(out, size, "%s+0x%llX", BaseName(module),
                  static_cast<unsigned long long>(address - base));
}

// The one line written in the progress file and at the top of the crash report.
// accessKind is ExceptionInformation[0] of an access violation: 0 read, 1 write, 8 execute.
inline void Summary(char* out, size_t size, uint32_t code, const char* where, bool haveAccess,
                    uint64_t accessKind, uint64_t accessAddress) {
    int used = std::snprintf(out, size, "0x%08X (%s) at %s", code, CodeName(code), where);
    if (haveAccess && used > 0 && static_cast<size_t>(used) < size) {
        const char* kind = accessKind == 0 ? "reading" : (accessKind == 1 ? "writing" : "executing");
        std::snprintf(out + used, size - static_cast<size_t>(used), ", %s 0x%llX", kind,
                      static_cast<unsigned long long>(accessAddress));
    }
}

// DXGI_ERROR_DEVICE_REMOVED, _HUNG, _RESET, _DRIVER_INTERNAL_ERROR.
inline bool IsDeviceLost(uint32_t hr) {
    return hr == 0x887A0005u || hr == 0x887A0006u || hr == 0x887A0007u || hr == 0x887A0020u;
}

inline const char* ResultName(uint32_t hr) {
    switch (hr) {
        case 0x887A0005u: return "DEVICE_REMOVED";
        case 0x887A0006u: return "DEVICE_HUNG";
        case 0x887A0007u: return "DEVICE_RESET";
        case 0x887A0020u: return "DRIVER_INTERNAL_ERROR";
        case 0x887A0001u: return "INVALID_CALL";
        case 0x8007000Eu: return "OUT_OF_MEMORY";
        case 0x80070057u: return "INVALID_ARG";
        case 0u: return "S_OK";
        default: return "?";
    }
}

// D3D12_AUTO_BREADCRUMB_OP, for the breadcrumbs of a lost device.
inline const char* BreadcrumbName(int op) {
    static const char* const names[] = {
        "SetMarker", "BeginEvent", "EndEvent", "DrawInstanced", "DrawIndexedInstanced",
        "ExecuteIndirect", "Dispatch", "CopyBufferRegion", "CopyTextureRegion", "CopyResource",
        "CopyTiles", "ResolveSubresource", "ClearRenderTargetView", "ClearUnorderedAccessView",
        "ClearDepthStencilView", "ResourceBarrier", "ExecuteBundle", "Present",
        "ResolveQueryData", "BeginSubmission", "EndSubmission"};
    return op >= 0 && op < static_cast<int>(sizeof(names) / sizeof(names[0])) ? names[op] : "op";
}

// The panel and preview copies: a texture row in a buffer has to start on a 256-byte line
// (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT). Not every headset's width times 4 is.
inline uint32_t AlignedPitch(uint32_t width, uint32_t bytesPerPixel) {
    const uint32_t row = width * bytesPerPixel;
    return (row + 255u) & ~255u;
}

// --- How much the minidump holds (crash_dump.txt: small, indirect, full; 2026-12-10) ------------
//
// The dumps of the spawn crashes held stacks only, so they could not say which encounter or roster
// was null. `indirect` adds the memory every stack and register pointer points near
// (MiniDumpWithIndirectlyReferencedMemory) and the modules' data (MiniDumpWithDataSegs).
enum class DumpKind : int { Small, Indirect, Full };

inline DumpKind ParseDumpKind(const char* text) {
    if (!text) return DumpKind::Indirect;
    auto has = [&](const char* word) {
        const size_t n = std::strlen(word);
        for (const char* p = text; *p; ++p) {
            size_t i = 0;
            while (i < n && p[i] && (p[i] | 0x20) == word[i]) ++i;
            if (i == n) return true;
        }
        return false;
    };
    if (has("full")) return DumpKind::Full;
    if (has("small")) return DumpKind::Small;
    return DumpKind::Indirect;
}

inline const char* DumpKindName(DumpKind k) {
    return k == DumpKind::Full ? "full" : (k == DumpKind::Small ? "small" : "indirect");
}

// The MINIDUMP_TYPE bits (dbghelp.h): Normal 0, WithDataSegs 0x1, WithFullMemory 0x2,
// WithUnloadedModules 0x20, WithIndirectlyReferencedMemory 0x40, WithThreadInfo 0x1000.
inline uint32_t DumpFlags(DumpKind k) {
    uint32_t f = 0x1000u | 0x20u;
    if (k == DumpKind::Indirect) f |= 0x40u | 0x1u;
    if (k == DumpKind::Full) f |= 0x2u | 0x1u;
    return f;
}

// The kept dumps: at most kKeptDumps, the oldest go (names sort by their time).
inline constexpr int kKeptDumps = 10;

// tsushimavr_crash_YYYYMMDD_HHMMSS.dmp
inline void DumpName(char* out, size_t size, int y, int mo, int d, int h, int mi, int s) {
    std::snprintf(out, size, "tsushimavr_crash_%04d%02d%02d_%02d%02d%02d.dmp", y, mo, d, h, mi, s);
}

// How many of `count` kept dumps (sorted oldest first) to delete so that kKeptDumps stay.
inline int DumpsToDelete(int count) { return count > kKeptDumps ? count - kKeptDumps : 0; }

// The spawn crashes' site (docs/SPAWN-NEVER-APPEARS.md): the encounter director's walks of its
// encounter's rosters with no null test. At +0xA49D23 the director is in r13, at +0xA4B5F8 in
// r14; the encounter is [director+0x28]; its lists +0x740/+0x748 and +0x758/+0x760.
inline constexpr uint64_t kDirectorWalkA = 0xA49D23, kDirectorWalkB = 0xA4B5F8;
inline constexpr uint64_t kDirectorEncounter = 0x28;
inline constexpr uint64_t kEncounterLists[2][2] = {{0x740, 0x748}, {0x758, 0x760}};
// 0 none, 1 the director in r13, 2 in r14.
inline int DirectorRegister(uint64_t rva) {
    return rva == kDirectorWalkA ? 1 : (rva == kDirectorWalkB ? 2 : 0);
}

}  // namespace tsv::crash
