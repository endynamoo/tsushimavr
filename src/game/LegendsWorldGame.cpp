#include "game/LegendsWorldGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "game/LegendsWorld.h"
#include "game/SteadyRender.h"

// legends_world.txt's probe (LegendsWorld.h has the rules and the static notes).
namespace tsv::legendsworld {
namespace {

constexpr const char* kName = "legends_world";

std::mutex g_lock;  // g_settings
Settings g_settings;
bool g_known = false;
std::atomic<uint32_t> g_version{0};

// The game's thread only (OnBlend).
uint32_t g_seenVersion = 0;
Settings g_now;
uint64_t g_nextProbeAt = 0;
int g_namesChecked = 0;  // 0 not yet, 1 all match, -1 a mismatch (the probe stays quiet)
uint32_t g_probes = 0;

// Every name of kLook against the exe's table (SteadyRender.h kNamesTable).
bool NamesMatch() {
    __try {
        const auto* table = reinterpret_cast<const char* const*>(
            reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + steady::kNamesTable);
        for (int i = 0; i < kLookCount; ++i) {
            const char* got = table[kLook[i].id];
            if (!got || std::strcmp(got, kLook[i].name) != 0) {
                Log("%s: probe: parameter %d is not %s in this exe; the probe stays off", kName,
                    kLook[i].id, kLook[i].name);
                return false;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("%s: probe: the exe's name table could not be read; the probe stays off", kName);
        return false;
    }
}

void Probe(const uint8_t* set) {
    if (!steady::LooksLikeSet(set)) {
        Log("%s: probe: the blended set does not look right; nothing read", kName);
        return;
    }
    // Log lines hold 2048 characters: the values go out in parts of at most ~1500.
    std::string line;
    line.reserve(2048);
    int missing = 0;
    int part = 0;
    for (int i = 0; i < kLookCount; ++i) {
        const Param& p = kLook[i];
        if (!EntryAt(set, p.id)) {
            ++missing;
            Log("%s: probe %u: %s is not at %d", kName, g_probes + 1, p.name, p.id);
            continue;
        }
        line += ' ';
        line += p.name;
        line += '=';
        line += FormatEntry(set + static_cast<size_t>(p.id) * kEntry);
        line += ';';
        if (line.size() > 1500 || i + 1 == kLookCount) {
            Log("%s: probe %u.%d:%s", kName, g_probes + 1, ++part, line.c_str());
            line.clear();
        }
    }
    if (!line.empty()) Log("%s: probe %u.%d:%s", kName, g_probes + 1, ++part, line.c_str());
    ++g_probes;
    if (missing) Log("%s: probe %u: %d parameter(s) not where expected", kName, g_probes, missing);
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    int bad = 0;
    const Settings s = Parse(exists, text, &bad);
    std::lock_guard lock(g_lock);
    if (g_known && Same(s, g_settings)) return;
    g_known = true;
    g_settings = s;
    g_version.fetch_add(1, std::memory_order_release);
    if (!s.on) {
        if (exists) Log("%s: off", kName);
        return;
    }
    Log("%s: on; probe %s (every %u ms)%s", kName, s.probe ? "on" : "off", s.probeMs,
        bad ? "; some words not understood (ignored)" : "");
}

void OnBlend(const uint8_t* set) {
    const uint32_t version = g_version.load(std::memory_order_acquire);
    if (version != g_seenVersion) {
        std::lock_guard lock(g_lock);
        g_now = g_settings;
        g_seenVersion = version;
        g_nextProbeAt = 0;
    }
    if (!g_now.on || !g_now.probe || !set) return;
    const uint64_t now = GetTickCount64();
    if (now < g_nextProbeAt) return;
    g_nextProbeAt = now + g_now.probeMs;
    if (g_namesChecked == 0) g_namesChecked = NamesMatch() ? 1 : -1;
    if (g_namesChecked < 0) return;
    Probe(set);
}

}  // namespace tsv::legendsworld
