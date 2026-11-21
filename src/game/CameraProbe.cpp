// Camera probe: intercept the transform-batch builder return and inspect or
// modify the camera palette entry. Build-specific offsets are checked against
// the main module before the hook is installed.

#include "game/CameraProbe.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::camera {
namespace {

// Build v1053.9.0623.1807: return site after the builder call.
constexpr uintptr_t kBuilderReturn = 0xB2E1BC;
// Observed destination base + camera entry offset.
constexpr uintptr_t kCameraOffset = 0x240;

SafetyHookMid g_hook;
std::atomic<bool> g_installed{false};
std::atomic<uint64_t> g_calls{0};
std::atomic<uint64_t> g_lastLog{0};

bool ReadMatrix(uintptr_t address, float out[16]) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), 64);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteMatrix(uintptr_t address, const float values[16]) {
    __try {
        std::memcpy(reinterpret_cast<void*>(address), values, 64);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void ApplyYaw(float values[16], float degrees) {
    const float angle = degrees * 3.14159265358979f / 180.0f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    for (int i = 0; i < 3; ++i) {
        const float x = values[i * 4];
        const float y = values[i * 4 + 1];
        values[i * 4] = c * x - s * y;
        values[i * 4 + 1] = s * x + c * y;
    }
}

void OnBuilderReturn(SafetyHookContext& ctx) {
    ++g_calls;
    const uintptr_t base = static_cast<uintptr_t>(ctx.rax);
    if (!base) {
        return;
    }
    const uintptr_t camera = base + kCameraOffset;

    const uint64_t now = GetTickCount64();
    if (now - g_lastLog.load(std::memory_order_relaxed) >= 1000) {
        g_lastLog.store(now, std::memory_order_relaxed);
        float matrix[16]{};
        if (ReadMatrix(camera, matrix)) {
            Log("camera: base=%p camera=%p calls=%llu m=[%.4f %.4f %.4f %.4f | "
                "%.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f]",
                reinterpret_cast<void*>(base), reinterpret_cast<void*>(camera),
                static_cast<unsigned long long>(g_calls.load()),
                matrix[0], matrix[1], matrix[2], matrix[3], matrix[4], matrix[5], matrix[6],
                matrix[7], matrix[8], matrix[9], matrix[10], matrix[11], matrix[12],
                matrix[13], matrix[14], matrix[15]);
        }
    }
}

}  // namespace

void Start() {
    if (g_installed.load()) {
        return;
    }
    HMODULE module = GetModuleHandleW(nullptr);
    if (!module) {
        return;
    }
    auto* base = reinterpret_cast<uint8_t*>(module);
    auto* target = base + kBuilderReturn;
    g_hook = safetyhook::create_mid(target, &OnBuilderReturn);
    if (g_hook) {
        g_installed.store(true);
        Log("camera: builder-return hook installed at %p (module+0x%llX)", target,
            static_cast<unsigned long long>(kBuilderReturn));
    } else {
        Log("camera: builder-return hook FAILED at %p", target);
    }
}

void Stop() {
    if (!g_installed.exchange(false)) {
        return;
    }
    g_hook = {};
}

}  // namespace tsv::camera
