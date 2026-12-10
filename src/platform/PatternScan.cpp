// Pattern scanning for Ghost of Tsushima, based on GoTFix's published
// signatures (MIT). Current-build validation happens at runtime: a signature
// that no longer matches is reported and its hook is skipped.

#include "platform/PatternScan.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <atomic>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "render/HeadsetResolutionGame.h"

namespace tsv::patterns {
namespace {

struct Pattern {
    const char* name;
    const char* text;
    int32_t offset;
};

// GoTFix 0.9.3 (commit 55ebc6a), kept verbatim for re-validation.
constexpr Pattern kPatterns[] = {
    {"resolution",
     "89 ?? ?? ?? ?? ?? C1 ?? 03 89 ?? ?? ?? ?? ?? 41 ?? ?? C1 ?? 03", 0},
    {"letterbox",
     "83 ?? ?? ?? ?? ?? 00 7C ?? 48 ?? ?? 48 ?? ?? FF 90 ?? ?? ?? ?? 84 ??", 9},
    {"cutscene_fov", "0F 28 ?? E8 ?? ?? ?? ?? F6 ?? ?? ?? ?? ?? 01", 0},
    {"aspect_limit",
     "89 ?? ?? 84 ?? 74 ?? 84 ?? 74 ?? 48 ?? ?? ?? 48 ?? ?? ?? E8 ?? ?? ?? ??", 0},
    {"fov_limit",
     "74 ?? F3 0F ?? ?? ?? ?? ?? ?? 0F ?? ?? ?? 88 ?? ?? ?? ?? ?? 0F ?? ?? ??", 2},
    {"movie_name", "F7 ?? ?? ?? ?? ?? 48 ?? ?? ?? 48 ?? ?? ?? 01 00 00 00", 0},
    {"movie_player",
     "0F ?? ?? 0F ?? ?? ?? 0F ?? ?? 73 ?? 0F ?? ?? 89 ?? ?? F3 0F ?? ?? F3 0F ?? ??", 0},
};

struct CompiledPattern {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> mask;  // 1 = compare, 0 = wildcard
    int32_t offset = 0;
};

bool Compile(const char* text, CompiledPattern& out) {
    const char* cursor = text;
    while (*cursor) {
        while (*cursor == ' ') {
            ++cursor;
        }
        if (!*cursor) {
            break;
        }
        if (cursor[0] == '?' && cursor[1] == '?') {
            out.bytes.push_back(0);
            out.mask.push_back(0);
            cursor += 2;
        } else {
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            const int hi = hex(cursor[0]);
            const int lo = hex(cursor[1]);
            if (hi < 0 || lo < 0) {
                return false;
            }
            out.bytes.push_back(static_cast<uint8_t>((hi << 4) | lo));
            out.mask.push_back(1);
            cursor += 2;
        }
    }
    return !out.bytes.empty();
}

struct ModuleImage {
    uint8_t* base = nullptr;
    size_t size = 0;
};

ModuleImage MainImage() {
    ModuleImage image{};
    HMODULE module = GetModuleHandleW(nullptr);
    if (!module) {
        return image;
    }
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return image;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<uint8_t*>(module) +
                                                   dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return image;
    }
    image.base = reinterpret_cast<uint8_t*>(module);
    image.size = nt->OptionalHeader.SizeOfImage;
    return image;
}

uint8_t* Find(const ModuleImage& image, const CompiledPattern& pattern) {
    if (!image.base || image.size < pattern.bytes.size()) {
        return nullptr;
    }
    const size_t limit = image.size - pattern.bytes.size();
    for (size_t i = 0; i <= limit; ++i) {
        if (pattern.mask[0] && image.base[i] != pattern.bytes[0]) {
            continue;
        }
        size_t j = 1;
        for (; j < pattern.bytes.size(); ++j) {
            if (pattern.mask[j] && image.base[i + j] != pattern.bytes[j]) {
                break;
            }
        }
        if (j == pattern.bytes.size()) {
            return image.base + i;
        }
    }
    return nullptr;
}

bool ReadBytes(uintptr_t address, void* out, size_t size) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void LogMemorySample(const char* label, uintptr_t address, size_t size) {
    if (!address) {
        return;
    }
    uint8_t buffer[128]{};
    if (size > sizeof(buffer)) {
        size = sizeof(buffer);
    }
    if (!ReadBytes(address, buffer, size)) {
        Log("fov: %s=%p unreadable", label, reinterpret_cast<void*>(address));
        return;
    }
    char hex[128 * 3 + 1]{};
    size_t used = 0;
    for (size_t i = 0; i < size; ++i) {
        used += std::snprintf(hex + used, sizeof(hex) - used, "%02X", buffer[i]);
    }
    Log("fov: %s=%p bytes=%s", label, reinterpret_cast<void*>(address), hex);
}

SafetyHookMid g_fovHook;
std::atomic<float> g_currentFov{0.0f};
std::atomic<uint64_t> g_currentFovTick{0};

void OnFov(SafetyHookContext& ctx) {
    const float fovRadians = ctx.xmm6.f32[0];
    g_currentFov.store(fovRadians, std::memory_order_relaxed);
    g_currentFovTick.store(GetTickCount64(), std::memory_order_relaxed);
    static uint64_t lastLog = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastLog < 1000) {
        return;
    }
    lastLog = now;

    Log("fov: radians=%.6f degrees=%.2f rip=%p rcx=%p rdx=%p r8=%p r9=%p rsi=%p rdi=%p",
        fovRadians, fovRadians * (180.0f / 3.14159265358979f),
        reinterpret_cast<void*>(ctx.rip), reinterpret_cast<void*>(ctx.rcx),
        reinterpret_cast<void*>(ctx.rdx), reinterpret_cast<void*>(ctx.r8),
        reinterpret_cast<void*>(ctx.r9), reinterpret_cast<void*>(ctx.rsi),
        reinterpret_cast<void*>(ctx.rdi));
    Log("fov: xmm0=%.6f xmm1=%.6f xmm2=%.6f xmm3=%.6f xmm4=%.6f xmm5=%.6f xmm6=%.6f",
        ctx.xmm0.f32[0], ctx.xmm1.f32[0], ctx.xmm2.f32[0], ctx.xmm3.f32[0],
        ctx.xmm4.f32[0], ctx.xmm5.f32[0], ctx.xmm6.f32[0]);

    LogMemorySample("rcx", ctx.rcx, 96);
    LogMemorySample("rdx", ctx.rdx, 96);
    LogMemorySample("r8", ctx.r8, 96);
    LogMemorySample("r9", ctx.r9, 96);
}

// The game's own resolution, where GoTFix reads it (CurrentResolutionMidHook: rdi the width,
// r9 the height, GoTFix 0.9.3, MIT). Read only, and only with resolution.txt
// (render/HeadsetResolutionGame.h): it says whether the game draws at the size the mod gave
// its swapchain.
SafetyHookMid g_resolutionHook;

// rbx is the renderer: +0x2B65AC/+0x2B65B0 the display's output size, copied just before
// (+0x4DB3D6, GhostOfTsushima.exe v1053.9.1110): the picture the game draws into the swapchain,
// from its top left (the safety net, headsetres::DrawnIn). Checked byte for byte at install.
bool g_outputReadable = false;

void OnResolution(SafetyHookContext& ctx) {
    const uint32_t width = static_cast<uint32_t>(ctx.rdi);
    const uint32_t height = static_cast<uint32_t>(ctx.r9);
    if (width < 64 || height < 64 || width > 16384 || height > 16384) return;
    uint32_t outputW = 0, outputH = 0;
    if (g_outputReadable && ctx.rbx) {
        std::memcpy(&outputW, reinterpret_cast<const void*>(ctx.rbx + 0x2B65AC), 4);
        std::memcpy(&outputH, reinterpret_cast<const void*>(ctx.rbx + 0x2B65B0), 4);
        if (outputW < 64 || outputH < 64 || outputW > 16384 || outputH > 16384) outputW = outputH = 0;
    }
    headsetres::GameResolution(width, height, outputW, outputH);
}

// The renderer's copy of the output's size, a little before the `resolution` place.
constexpr uint8_t kOutputCopy[] = {0x8B, 0x50, 0x0C, 0x8B, 0x40, 0x08, 0x89, 0x83, 0xAC,
                                   0x65, 0x2B, 0x00, 0x89, 0x93, 0xB0, 0x65, 0x2B, 0x00};
constexpr ptrdiff_t kOutputCopyBack = 0xAF;  // +0x4DB3D0 from +0x4DB47F

// The movie player: only notes when it runs (POV cutscenes, docs/CUTSCENE-POV.md). GoTFix
// hooks the same place to crop movies; nothing here changes a register.
SafetyHookMid g_movieHook;
std::atomic<uint64_t> g_movieTick{0};
std::atomic<uint64_t> g_movieCalls{0};

void OnMovie(SafetyHookContext&) {
    const uint64_t now = GetTickCount64();
    const uint64_t last = g_movieTick.exchange(now, std::memory_order_relaxed);
    const uint64_t calls = g_movieCalls.fetch_add(1, std::memory_order_relaxed) + 1;
    if (last == 0 || now - last > 2000) {
        Log("patterns: movie player running (a pre-rendered movie; %llu calls so far)",
            static_cast<unsigned long long>(calls));
    }
}

}  // namespace

void ScanAndHook() {
    const ModuleImage image = MainImage();
    if (!image.base) {
        Log("patterns: cannot resolve main image");
        return;
    }
    Log("patterns: main image base=%p size=0x%zX", image.base, image.size);

    for (const Pattern& pattern : kPatterns) {
        CompiledPattern compiled{};
        compiled.offset = pattern.offset;
        if (!Compile(pattern.text, compiled)) {
            Log("patterns: %s invalid", pattern.name);
            continue;
        }
        uint8_t* hit = Find(image, compiled);
        if (!hit) {
            Log("patterns: %s MISS", pattern.name);
            continue;
        }
        uint8_t* target = hit + pattern.offset;
        Log("patterns: %s hit at %p (module+0x%llX)", pattern.name, target,
            static_cast<unsigned long long>(target - image.base));

        if (std::strcmp(pattern.name, "cutscene_fov") == 0) {
            g_fovHook = safetyhook::create_mid(target, &OnFov);
            if (g_fovHook) {
                Log("patterns: cutscene_fov mid hook installed at %p", target);
            } else {
                Log("patterns: cutscene_fov mid hook FAILED");
            }
        }
        if (std::strcmp(pattern.name, "resolution") == 0 && headsetres::Active()) {
            g_outputReadable = target - kOutputCopyBack >= image.base &&
                               std::memcmp(target - kOutputCopyBack, kOutputCopy, sizeof(kOutputCopy)) == 0;
            if (!g_outputReadable) {
                Log("patterns: resolution: the renderer's output size is not this build's place: "
                    "the safety net only knows the render size");
            }
            // The game's display made to follow the swapchain (bout 246).
            headsetres::InstallDisplayHooks(image.base, image.size);
            g_resolutionHook = safetyhook::create_mid(target, &OnResolution);
            Log("patterns: resolution mid hook (read only, resolution.txt) %s at %p",
                g_resolutionHook ? "installed" : "FAILED", target);
        }
        if (std::strcmp(pattern.name, "movie_player") == 0) {
            g_movieHook = safetyhook::create_mid(target, &OnMovie);
            Log("patterns: movie_player mid hook %s at %p", g_movieHook ? "installed" : "FAILED",
                target);
        }
    }
}

}  // namespace tsv::patterns

namespace tsv::patterns {

float CurrentFov() {
    return g_currentFov.load(std::memory_order_relaxed);
}

unsigned long long CurrentFovTick() {
    return g_currentFovTick.load(std::memory_order_relaxed);
}

unsigned long long MovieTick() {
    return g_movieTick.load(std::memory_order_relaxed);
}

}  // namespace tsv::patterns
