#pragma once

// Bigger stacks for the NVIDIA driver's own threads.
//
// Why: on an RTX 5070 Ti with driver 617.42 (2026-12-04), every VR start crashed with a stack
// overflow (0xC00000FD) in nvgpucomp64.dll, on threads that nvwgf2umx.dll starts for its
// shader compiles (the minidump: two at once, from its disk-cache code, and neither the
// game's nor the mod's code on their stacks). The driver makes some of its threads with a
// 64 KB stack (nvwgf2umx.dll+0x719BF1: _beginthreadex with 0x10000 bytes and
// STACK_SIZE_PARAM_IS_A_RESERVATION), and its compiler overflowed one after ~53 KB, wanting
// ~35 KB more at once. The mod hooks kernel32's CreateThread (the driver's import; KERNELBASE's
// is not on that path, see DriverStack.cpp) and, when the call comes from the driver
// (nvwgf2umx*.dll or nvgpucomp*.dll), gives a reservation under kMinimumReserve that minimum.
// It only reserves address space: the stack still commits page by page as it grows.
// no_driver_stack_fix.txt in the game folder leaves the driver's stacks as they are.

#include <cstddef>
#include <cstdint>
#include <string>

namespace tsv::driverstack {

inline constexpr uint32_t kReservationFlag = 0x00010000u;  // STACK_SIZE_PARAM_IS_A_RESERVATION
inline constexpr size_t kMinimumReserve = 1024u * 1024u;   // the game exe's own default
inline constexpr const wchar_t* kOffFile = L"no_driver_stack_fix.txt";

struct ThreadStack {
    size_t size = 0;
    uint32_t flags = 0;
    bool changed = false;
};

// The stack to ask for instead. Only an explicit reservation below `minimum` grows: a size
// of 0 takes the exe's default (1 MB), and a commit size (no reservation flag) reserves at
// least the default too, so neither is small.
inline ThreadStack Ensure(size_t size, uint32_t flags, size_t minimum = kMinimumReserve) {
    ThreadStack out{size, flags, false};
    if ((flags & kReservationFlag) && size != 0 && size < minimum) {
        out.size = minimum;
        out.changed = true;
    }
    return out;
}

// Whether a module's file name (a full path or just the name) is one of NVIDIA's D3D
// driver or its shader compiler: nvwgf2umx.dll (and its _cfg and similar variants) or
// nvgpucomp64.dll / nvgpucomp32.dll.
inline bool IsNvidiaDriverModule(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
    for (wchar_t& c : name) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    const auto starts = [&](const wchar_t* prefix) { return name.rfind(prefix, 0) == 0; };
    const bool dll = name.size() > 4 && name.compare(name.size() - 4, 4, L".dll") == 0;
    return dll && (starts(L"nvwgf2um") || starts(L"nvgpucomp"));
}

// Hooks CreateThread, unless kOffFile is in `dir` (the game folder, with its slash).
void Install(const std::wstring& dir);
void Remove();

}  // namespace tsv::driverstack
