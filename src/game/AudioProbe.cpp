#include "game/AudioProbe.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <algorithm>
#include <unordered_map>
#include <vector>

#include "common/Log.h"
#include "safetyhook.hpp"

namespace tsv::audio {
namespace {

// Body of AK::SoundEngine::SetPosition(AkGameObjectID rcx, const AkTransform& rdx).
// The exported stub at +0xF12BF0 only range-checks the ID and jumps here, so [rsp]
// is still the caller's return address. AkTransform: front +0x00, top +0x0C,
// position +0x18, three floats each.
constexpr uint32_t kSetPositionBody = 0xF12C10;
constexpr uint64_t kMainListener = 0;  // registered as "Listener" at +0x5B929E
constexpr float kJumpDegrees = 10.0f;
constexpr int kMaxSites = 4;

struct Transform {
    float front[3];
    float top[3];
    float position[3];
};

struct Site {
    uint32_t rva = 0;
    uint32_t thread = 0;
    uint32_t calls = 0;
    Transform last{};
};

SafetyHookMid g_hook;
uintptr_t g_base = 0;

std::mutex g_mutex;
Site g_sites[kMaxSites];
Transform g_previous{};
bool g_havePrevious = false;
uint32_t g_calls = 0;
uint32_t g_facingJumps = 0;
uint32_t g_positionJumps = 0;
float g_largestTurn = 0.0f;
uint64_t g_windowStart = 0;

// Left/right placement of every positioned sound object, as the listener hears it.
// pan is -1..1: the sideways part of the direction from the listener to the sound.
struct Emitter {
    Transform transform{};
    uint32_t site = 0;
    bool havePan = false;
    float pan = 0.0f;
    uint32_t updates = 0;   // SetPosition calls this second
    uint32_t sideJumps = 0; // pan changed by more than 0.5 in one step this second
    float nearest = 1.0e9f;
    float farthest = 0.0f;
    float minPan = 1.0f;
    float maxPan = -1.0f;
};
std::unordered_map<uint64_t, Emitter> g_emitters;

void UpdatePan(Emitter& e) {
    if (!g_havePrevious) {
        return;
    }
    const Transform& l = g_previous;
    const float right[3] = {l.top[1] * l.front[2] - l.top[2] * l.front[1],
                            l.top[2] * l.front[0] - l.top[0] * l.front[2],
                            l.top[0] * l.front[1] - l.top[1] * l.front[0]};
    float squared = 0.0f, side = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = e.transform.position[i] - l.position[i];
        squared += d * d;
        side += d * right[i];
    }
    const float distance = std::sqrt(squared);
    if (!(distance > 0.01f) || !std::isfinite(distance)) {
        return;
    }
    const float pan = side / distance;
    if (e.havePan && std::fabs(pan - e.pan) > 0.5f) {
        ++e.sideJumps;
    }
    e.havePan = true;
    e.pan = pan;
    e.nearest = (std::min)(e.nearest, distance);
    e.farthest = (std::max)(e.farthest, distance);
    e.minPan = (std::min)(e.minPan, pan);
    e.maxPan = (std::max)(e.maxPan, pan);
}

// The worst side-switchers and the closest sounds, then start a new second.
void LogEmitters() {
    std::vector<std::pair<uint64_t, Emitter*>> list;
    uint32_t jumping = 0, jumpingNear = 0, nearCount = 0;
    for (auto& [id, e] : g_emitters) {
        if (!e.havePan || e.farthest <= 0.0f) {
            continue;
        }
        const bool close = e.nearest < 1.0f;  // metres
        nearCount += close ? 1 : 0;
        jumping += e.sideJumps ? 1 : 0;
        jumpingNear += e.sideJumps && close ? 1 : 0;
        list.emplace_back(id, &e);
    }
    std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) {
        return a.second->sideJumps != b.second->sideJumps
                   ? a.second->sideJumps > b.second->sideJumps
                   : a.second->nearest < b.second->nearest;
    });
    Log("audio: sounds=%zu within 1 m=%u switching sides=%u (within 1 m: %u)", list.size(),
        nearCount, jumping, jumpingNear);
    for (size_t i = 0; i < list.size() && i < 6; ++i) {
        const Emitter& e = *list[i].second;
        Log("audio:   sound=%llu ret=+0x%X updates=%u switches=%u distance=%.1f..%.1f "
            "pan=%.2f..%.2f",
            static_cast<unsigned long long>(list[i].first), e.site, e.updates, e.sideJumps,
            e.nearest, e.farthest, e.minPan, e.maxPan);
    }
    for (auto& entry : g_emitters) {
        Emitter& e = entry.second;
        e.updates = e.sideJumps = 0;
        e.nearest = 1.0e9f;
        e.farthest = 0.0f;
        e.minPan = 1.0f;
        e.maxPan = -1.0f;
    }
    if (g_emitters.size() > 2048) {
        g_emitters.clear();
    }
}

bool Read(const void* from, void* to, size_t size) {
    __try {
        std::memcpy(to, from, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

float AngleDegrees(const float a[3], const float b[3]) {
    float dot = 0.0f, aa = 0.0f, bb = 0.0f;
    for (int i = 0; i < 3; ++i) {
        dot += a[i] * b[i];
        aa += a[i] * a[i];
        bb += b[i] * b[i];
    }
    const float length = std::sqrt(aa * bb);
    if (!(length > 1.0e-6f)) {
        return 0.0f;
    }
    const float c = dot / length;
    return std::acos(c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c)) * 57.2957795f;
}

void LogWindow(uint64_t now) {
    Log("audio: listener updates=%u facing jumps(>%.0f deg)=%u largest=%.1f deg "
        "position jumps(>0.5 m)=%u",
        g_calls, kJumpDegrees, g_facingJumps, g_largestTurn, g_positionJumps);
    for (Site& site : g_sites) {
        if (!site.calls) {
            continue;
        }
        const Transform& t = site.last;
        Log("audio:   from ret=+0x%X thread=%u calls=%u front=(%.2f,%.2f,%.2f) "
            "top=(%.2f,%.2f,%.2f) pos=(%.1f,%.1f,%.1f)",
            site.rva, site.thread, site.calls, t.front[0], t.front[1], t.front[2], t.top[0],
            t.top[1], t.top[2], t.position[0], t.position[1], t.position[2]);
        site = Site{};
    }
    LogEmitters();
    g_calls = g_facingJumps = g_positionJumps = 0;
    g_largestTurn = 0.0f;
    g_windowStart = now;
}

void OnSetPosition(SafetyHookContext& ctx) {
    Transform transform{};
    uintptr_t returnAddress = 0;
    if (!Read(reinterpret_cast<const void*>(ctx.rdx), &transform, sizeof(transform)) ||
        !Read(reinterpret_cast<const void*>(ctx.rsp), &returnAddress, sizeof(returnAddress))) {
        return;
    }
    const uint32_t rva = static_cast<uint32_t>(returnAddress - g_base);
    const uint64_t now = GetTickCount64();

    std::lock_guard lock(g_mutex);
    if (ctx.rcx != kMainListener) {
        if (ctx.rcx > 3) {  // 1 pad, 2 haptics, 3 quad delay: not world sounds
            Emitter& e = g_emitters[ctx.rcx];
            e.transform = transform;
            e.site = rva;
            ++e.updates;
            UpdatePan(e);
        }
        return;
    }
    if (g_havePrevious) {
        const float turn = AngleDegrees(g_previous.front, transform.front);
        g_largestTurn = turn > g_largestTurn ? turn : g_largestTurn;
        if (turn > kJumpDegrees) {
            ++g_facingJumps;
        }
        float squared = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const float d = transform.position[i] - g_previous.position[i];
            squared += d * d;
        }
        if (squared > 0.5f * 0.5f) {  // metres
            ++g_positionJumps;
        }
    }
    g_previous = transform;
    g_havePrevious = true;
    for (auto& entry : g_emitters) {
        UpdatePan(entry.second);
    }
    ++g_calls;
    const uint32_t thread = GetCurrentThreadId();
    for (Site& site : g_sites) {
        if (!site.calls || (site.rva == rva && site.thread == thread)) {
            site.rva = rva;
            site.thread = thread;
            ++site.calls;
            site.last = transform;
            break;
        }
    }
    if (!g_windowStart) {
        g_windowStart = now;
    } else if (now - g_windowStart >= 1000) {
        LogWindow(now);
    }
}

}  // namespace

void Start(const std::wstring& dir) {
    if (GetFileAttributesW((dir + L"audio_probe.txt").c_str()) == INVALID_FILE_ATTRIBUTES) {
        return;
    }
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + kSetPositionBody),
                                    &OnSetPosition);
    Log("audio: listener probe %s", g_hook ? "installed" : "FAILED");
}

void Stop() {
    g_hook = {};
}

}  // namespace tsv::audio
