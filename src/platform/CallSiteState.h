#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>

namespace tsv::sites {

// The transform object seen in RBX at the camera post-process hook
// (module+0xB2E7F9). The camera probe publishes it every call so hw.trigger can
// ask for it as "rbx=caller" instead of copying a session-specific heap address
// by hand.
//
// Two entries cover the double-buffered objects this game uses: [0] is the
// newest and [1] is the object it replaced.
struct CameraCallerState {
    std::atomic<uintptr_t> object{0};
    std::atomic<uint64_t> stamp{0};
};

inline CameraCallerState g_cameraCaller[2];

inline void PublishCameraCaller(uintptr_t object) {
    if (!object) {
        return;
    }
    const uint64_t now = GetTickCount64();
    if (g_cameraCaller[0].object.load(std::memory_order_relaxed) == object) {
        g_cameraCaller[0].stamp.store(now, std::memory_order_relaxed);
        return;
    }
    const uintptr_t previous = g_cameraCaller[0].object.load(std::memory_order_relaxed);
    const uint64_t previousStamp = g_cameraCaller[0].stamp.load(std::memory_order_relaxed);
    g_cameraCaller[1].object.store(previous, std::memory_order_relaxed);
    g_cameraCaller[1].stamp.store(previousStamp, std::memory_order_relaxed);
    g_cameraCaller[0].stamp.store(now, std::memory_order_relaxed);
    g_cameraCaller[0].object.store(object, std::memory_order_relaxed);
}

// which == 0 returns the newest object, 1 the one before it. Returns 0 when
// nothing was published within maxAgeMs (the hook is not running yet).
inline uintptr_t LatestCameraCaller(int which, uint64_t maxAgeMs) {
    if (which < 0 || which > 1) {
        return 0;
    }
    const uint64_t stamp = g_cameraCaller[which].stamp.load(std::memory_order_relaxed);
    const uintptr_t object = g_cameraCaller[which].object.load(std::memory_order_relaxed);
    if (!stamp || !object) {
        return 0;
    }
    if (GetTickCount64() - stamp > maxAgeMs) {
        return 0;
    }
    return object;
}

}  // namespace tsv::sites
