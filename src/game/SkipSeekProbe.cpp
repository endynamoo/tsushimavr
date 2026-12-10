#include "game/SkipSeekProbe.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>

#include "common/Log.h"

namespace tsv::skipseek {
namespace {

// --- The game (Steam build v1053.9.1110.1020, read with pefile and capstone) ---------------
//
// +0xA332E0 is the in-engine cutscene camera's per-frame method (in the vtable at +0x12281B0). Its
// `this` (rcx, kept in rbx) is a part of an object at -0x290 (rsi). It runs only while the main
// view's +0x730 is that object. It asks +0xA317A0 for the animated object whose bone is the camera
// ([rbp - 0x10], refcounted; [rbp - 8] the bone, [rbp - 4] a second bone whose height is the FOV),
// builds the pose from the bone's matrix and calls View::SetPose (+0x8072C0) at +0xA3365F. So the
// cutscene's camera is an animated actor: the timeline is that actor's animation.
constexpr uint32_t kCameraSite = 0xA33664;      // SetPose's return offset
constexpr uint32_t kCallSetPose = 0xA3365F;     // e8 5c 3c dd ff: call +0x8072C0
constexpr uint8_t kCallBytes[] = {0xE8, 0x5C, 0x3C, 0xDD, 0xFF, 0x48, 0x8B, 0x4D, 0xF0};
constexpr uint32_t kOwnerFromPart = 0xA33309;   // 48 8d b1 70 fd ff ff: lea rsi, [rcx - 0x290]
constexpr uint8_t kOwnerBytes[] = {0x48, 0x8D, 0xB1, 0x70, 0xFD, 0xFF, 0xFF};
constexpr uintptr_t kViewOwner = 0x730;

// +0x181A820: the audio-timed subtitles. +0x5BDBA0 (a sound's update, via +0x5BDCF0) passes each
// playing voice line's Wwise position (AK::SoundEngine::GetSourcePlayPosition, exported at
// +0xF1F410) to +0xA8CDF0, which finds the entry with that id among the pointers at +0xB0 (count at
// +0xF0) and stores the position (s) at entry +0x14 (+0x10 a state: 1 playing, 2 past).
constexpr uintptr_t kSubtitles = 0x181A820;
constexpr uintptr_t kSubtitleList = 0xB0;
constexpr uintptr_t kSubtitleCount = 0xF0;
// The 1440-a-second game clock (RE-NOTES.md) and the game's time scale (CutsceneSkipGame.cpp).
constexpr uintptr_t kGameTicks = 0x149EDF4;
constexpr uintptr_t kGameScale = 0x149EE00;

constexpr size_t kRegionBytes = 0x800;
constexpr int kRegions = 4;
const char* const kRegionNames[kRegions] = {"owner", "actor", "owner+0x38", "[owner+0x38]+0x2F8"};

std::atomic<bool> g_on{false};
std::atomic<int> g_codeOk{-1};

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool Read(uintptr_t from, T* out) {
    return Copy(from, out, sizeof(T));
}

uint32_t Rva(uintptr_t p) {
    const uintptr_t base = Base();
    return p >= base && p < base + 0x4000000 ? static_cast<uint32_t>(p - base) : 0;
}

bool CheckCode() {
    int state = g_codeOk.load(std::memory_order_relaxed);
    if (state >= 0) return state == 1;
    uint8_t call[sizeof(kCallBytes)]{};
    uint8_t owner[sizeof(kOwnerBytes)]{};
    const bool ok = Copy(Base() + kCallSetPose, call, sizeof(call)) &&
                    Copy(Base() + kOwnerFromPart, owner, sizeof(owner)) &&
                    std::memcmp(call, kCallBytes, sizeof(call)) == 0 &&
                    std::memcmp(owner, kOwnerBytes, sizeof(owner)) == 0;
    g_codeOk.store(ok ? 1 : 0, std::memory_order_relaxed);
    Log(ok ? "skipseek: the cutscene camera's code checked (+0x%X, +0x%X)"
           : "skipseek: NOT available: the code at +0x%X or +0x%X is not the cutscene camera's "
             "(another game build?)",
        kCallSetPose, kOwnerFromPart);
    return ok;
}

struct Region {
    uintptr_t at = 0;
    bool have = false;
    alignas(16) uint8_t bytes[kRegionBytes]{};
    uint8_t hits[kRegionBytes / 4]{};  // seconds in a row a field moved like a clock
};

Region g_regions[kRegions];
uint64_t g_lastSample = 0;
uint32_t g_lastTicks = 0;
uint64_t g_runStart = 0;
uint64_t g_lastSeen = 0;

void Sample(uintptr_t at, Region& r, const char* name, float realS, float gameS) {
    alignas(16) uint8_t now[kRegionBytes];
    if (!at || !Copy(at, now, sizeof(now))) {
        r.have = false;
        r.at = at;
        return;
    }
    if (!r.have || r.at != at) {
        std::memcpy(r.bytes, now, sizeof(now));
        std::memset(r.hits, 0, sizeof(r.hits));
        r.at = at;
        r.have = true;
        uintptr_t vt = 0;
        Read(at, &vt);
        Log("skipseek: %s = %p (vtable +0x%X)", name, reinterpret_cast<void*>(at), Rva(vt));
        return;
    }
    int shown = 0;
    for (size_t i = 0; i < kRegionBytes / 4; ++i) {
        float f0, f1;
        int32_t i0, i1;
        std::memcpy(&f0, r.bytes + i * 4, 4);
        std::memcpy(&f1, now + i * 4, 4);
        std::memcpy(&i0, r.bytes + i * 4, 4);
        std::memcpy(&i1, now + i * 4, 4);
        bool clock = false;
        float rate = 0.0f;
        const char* kind = "f";
        if (std::isfinite(f0) && std::isfinite(f1) && std::fabs(f1) < 100000.0f &&
            std::fabs(f0) > 1e-6f) {
            const float d = f1 - f0;
            // seconds, frames (30 or 60 a second) or a 0..1 share of a long scene
            if (d > 0.0f && d < realS * 400.0f) {
                clock = true;
                rate = d / realS;
            }
        }
        if (!clock && (i0 != i1) && std::abs(i0) < 100000000 && std::abs(i1) < 100000000 &&
            i1 - i0 > 0 && static_cast<float>(i1 - i0) < realS * 20000.0f &&
            static_cast<float>(i1 - i0) > realS * 5.0f) {
            clock = true;
            rate = static_cast<float>(i1 - i0) / realS;
            kind = "i";
        }
        r.hits[i] = clock ? static_cast<uint8_t>(r.hits[i] < 250 ? r.hits[i] + 1 : 250) : 0;
        if (r.hits[i] >= 2 && shown < 16) {
            ++shown;
            Log("skipseek:   %s +0x%03X %s %.4g (+%.4g/s real, %.4g/game s)", name,
                static_cast<unsigned>(i * 4), kind,
                kind[0] == 'f' ? static_cast<double>(f1) : static_cast<double>(i1),
                static_cast<double>(rate),
                gameS > 0.0f ? static_cast<double>(rate * realS / gameS) : -1.0);
        }
    }
    std::memcpy(r.bytes, now, sizeof(now));
}

void LogSubtitles() {
    const uintptr_t mgr = Base() + kSubtitles;
    int32_t count = 0;
    if (!Read(mgr + kSubtitleCount, &count) || count <= 0) return;
    if (count > 8) count = 8;
    for (int i = 0; i < count; ++i) {
        uintptr_t entry = 0;
        int32_t id = 0, state = 0;
        float time = 0.0f;
        if (!Read(mgr + kSubtitleList + 8 * i, &entry) || !Read(entry, &id) ||
            !Read(entry + 0x10, &state) || !Read(entry + 0x14, &time)) {
            continue;
        }
        Log("skipseek:   voice line %d: id %d state %d audio position %.2f s", i, id, state,
            time);
    }
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    const bool on = switches::SwitchOn(dir, L"skip_seek.txt");
    if (on != g_on.exchange(on, std::memory_order_relaxed)) {
        Log("skipseek: probe %s (skip_seek.txt)", on ? "ON" : "off");
    }
}

void OnScriptedPose(uint32_t site, uintptr_t rbx, uintptr_t rsi, uintptr_t rbp, uintptr_t view) {
    if (!g_on.load(std::memory_order_relaxed) || site != kCameraSite || !CheckCode()) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastSeen > 2000) {
        g_runStart = now;
        g_lastSample = 0;
        for (auto& r : g_regions) r.have = false;
    }
    g_lastSeen = now;
    if (g_lastSample && now - g_lastSample < 1000) return;

    uint32_t ticks = 0;
    float scale = -1.0f;
    Read(Base() + kGameTicks, &ticks);
    Read(Base() + kGameScale, &scale);
    const float realS = g_lastSample ? static_cast<float>(now - g_lastSample) / 1000.0f : 0.0f;
    const float gameS = g_lastSample ? static_cast<float>(ticks - g_lastTicks) / 1440.0f : 0.0f;
    g_lastSample = now;
    g_lastTicks = ticks;

    uintptr_t viewOwner = 0, actor = 0, sub = 0, anim = 0;
    int32_t bones[2]{-1, -1};
    Read(view + kViewOwner, &viewOwner);
    Read(rbp - 0x10, &actor);
    Read(rbp - 0x8, &bones);
    Read(rsi + 0x38, &sub);
    if (sub) Read(sub + 0x2F8, &anim);
    Log("skipseek: %.1f s in the cutscene camera: part %p owner %p (view +0x730 %p%s) actor %p "
        "bones %d %d; game clock %.2f s in %.2f s real, scale %.2f",
        static_cast<float>(now - g_runStart) / 1000.0f, reinterpret_cast<void*>(rbx),
        reinterpret_cast<void*>(rsi), reinterpret_cast<void*>(viewOwner),
        viewOwner == rsi ? ", the same" : ", NOT the same", reinterpret_cast<void*>(actor),
        bones[0], bones[1], gameS, realS, scale);
    const uintptr_t at[kRegions] = {rsi, actor, sub, anim};
    for (int i = 0; i < kRegions; ++i) {
        Sample(at[i], g_regions[i], kRegionNames[i], realS > 0.0f ? realS : 1.0f, gameS);
    }
    LogSubtitles();
}

bool TrySeekToEnd() {
    if (!g_on.load(std::memory_order_relaxed)) return false;
    Log("skipseek: no seek or end method of the cutscene's player is known yet: the "
        "fast-forward runs");
    return false;
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "skipseek"; }
    std::wstring_view Switch() const override { return L"skip_seek.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        skipseek::ReadSwitch(v.Dir());
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::skipseek
