#include "game/LegendsWorldGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include <vector>

#include "common/Log.h"
#include "game/Fortress.h"
#include "game/LegendsWorld.h"
#include "game/MushinStormGame.h"
#include "game/OccupationGame.h"
#include "game/SteadyRender.h"

// legends_world.txt's probe and red (LegendsWorld.h has the rules and the static notes).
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
std::vector<Red> g_recipe;
uint64_t g_nextProbeAt = 0;
int g_namesChecked = 0;  // 0 not yet, 1 all match, -1 a mismatch (the probe and red stay quiet)
uint32_t g_probes = 0;
Ease g_ease;
uint64_t g_nextRedLog = 0;
bool g_redWriting = false;
const char* g_redWhy = "";

// The camps (NoteImage, once a second; read by OnBlend).
constexpr uint32_t kCampReadMs = 1000;
constexpr uint64_t kPlayFreshMs = 500;  // no image of play this long: a menu or a load
std::atomic<bool> g_wantCamps{false};   // red on and not everywhere
std::atomic<uint64_t> g_playAt{0};      // the last image of play (ms)
std::atomic<float> g_campM{-1.0f};      // the nearest occupied camp, flat metres (-1: none)
std::atomic<int32_t> g_campKind{-1};
uint64_t g_nextCampRead = 0;
uint64_t g_campKey = 0;
std::string g_campWhy;  // why the camps did not read (logged when it changes)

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
    g_wantCamps.store(s.on && s.red && !s.everywhere, std::memory_order_relaxed);
    g_version.fetch_add(1, std::memory_order_release);
    if (!s.on) {
        if (exists) Log("%s: off", kName);
        return;
    }
    char red[160] = "off";
    if (s.red) {
        std::snprintf(red, sizeof(red), "on (%s; near %.0f m, far %.0f m; strength %.2f; ease %.1f s; %zu override(s))",
                      s.everywhere ? "everywhere" : "near occupied camps", s.nearM, s.farM, s.strength,
                      s.easeMs / 1000.0, s.overrides.size());
    }
    Log("%s: on; probe %s (every %u ms); red %s%s", kName, s.probe ? "on" : "off", s.probeMs, red,
        bad ? "; some words not understood (ignored)" : "");
    if (s.red) {
        for (const Red& r : Recipe(s)) {
            const char* op = r.op == Op::To ? "to" : r.op == Op::AtLeast ? "at least" : r.op == Op::Add ? "plus" : "times";
            if (r.type == kFloat)
                Log("%s: red look: %s %s %.3f", kName, NameOf(r.id), op, r.v[0]);
            else
                Log("%s: red look: %s %s (%.3f %.3f %.3f)", kName, NameOf(r.id), op, r.v[0], r.v[1], r.v[2]);
        }
    }
}

void NoteImage(bool gameplay, bool menu) {
    const uint64_t now = GetTickCount64();
    if (gameplay && !menu) g_playAt.store(now, std::memory_order_relaxed);
    if (!g_wantCamps.load(std::memory_order_relaxed)) {
        g_nextCampRead = 0;
        return;
    }
    if (!gameplay || menu || now < g_nextCampRead) return;
    g_nextCampRead = now + kCampReadMs;
    std::string why;
    float bestM = -1.0f;
    int32_t bestKind = -1;
    uint64_t bestKey = 0;
    std::vector<occupation::Location> locations;
    int bad = 0;
    float jin[3] = {};
    const uintptr_t hero = occupation::JinNow();
    if (!occupation::ReadLocations(&locations, &bad)) {
        why = "the map locations could not be read (the game's code, or the world is not ready)";
    } else if (occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) {
        why = "the map locations do not read as this build's";
    } else if (!hero || !occupation::PlaceOf(hero, jin)) {
        why = "Jin's place did not read";
    } else {
        // The fortress kinds fortress.txt uses by default (Fortress.h DefaultFortKind), occupied.
        for (const occupation::Location& l : locations) {
            if (l.classId != 0x116 || !fortress::DefaultFortKind(l.kind) || !l.posRead ||
                !l.occupiedRead || l.occupied != 1)
                continue;
            const float m = fortress::FlatMeters(l.pos, jin);
            if (bestM < 0.0f || m < bestM) {
                bestM = m;
                bestKind = l.kind;
                const occupation::Task& t = l.task[occupation::kOccupied];
                bestKey = t.set ? t.id : 0;
            }
        }
    }
    if (why != g_campWhy) {
        g_campWhy = why;
        if (!why.empty()) Log("%s: red: no camps: %s", kName, why.c_str());
    }
    if (bestKey != g_campKey) {
        g_campKey = bestKey;
        if (bestM >= 0.0f)
            Log("%s: red: the nearest occupied camp is %s 0x%016llX, %.0f m", kName,
                fortress::KindName(bestKind), static_cast<unsigned long long>(bestKey), bestM);
        else if (why.empty())
            Log("%s: red: no occupied camp on the map", kName);
    }
    g_campM.store(bestM, std::memory_order_relaxed);
    g_campKind.store(bestKind, std::memory_order_relaxed);
}

void OnBlend(uint8_t* set, bool cutscene) {
    const uint32_t version = g_version.load(std::memory_order_acquire);
    if (version != g_seenVersion) {
        std::lock_guard lock(g_lock);
        g_now = g_settings;
        g_seenVersion = version;
        g_nextProbeAt = 0;
        g_recipe = Recipe(g_now);
    }
    if (!g_now.on || !set) return;
    const uint64_t now = GetTickCount64();
    if (g_namesChecked == 0 && (g_now.probe || g_now.red)) g_namesChecked = NamesMatch() ? 1 : -1;
    if (g_namesChecked < 0) return;
    // The probe first: the game's own values (and Mushin's storm's), before the red.
    if (g_now.probe && now >= g_nextProbeAt) {
        g_nextProbeAt = now + g_now.probeMs;
        Probe(set);
    }
    if (!g_now.red) {
        g_ease = Ease{};
        g_redWriting = false;
        return;
    }
    // The weight: the camp's distance (or everywhere), none in a menu or while the storm writes;
    // a cutscene drops it at once.
    const bool play = now - g_playAt.load(std::memory_order_relaxed) < kPlayFreshMs;
    const bool storm = mushin::StormWrites();
    const float campM = g_campM.load(std::memory_order_relaxed);
    float target = g_now.everywhere ? 1.0f : CampWeight(campM, g_now.nearM, g_now.farM);
    const char* why = g_now.everywhere ? "everywhere" : campM < 0.0f ? "no occupied camp" : "camp";
    if (!play) {
        target = 0.0f;
        why = "a menu or a load";
    }
    if (storm) {
        target = 0.0f;
        why = "Mushin's storm";
    }
    if (cutscene) why = "a cutscene";
    const float w = g_ease.Step(target, now, g_now.easeMs, cutscene) * g_now.strength;
    if (!(w > 0.0f)) {
        if (g_redWriting) {
            g_redWriting = false;
            Log("%s: red: 0 (%s): the game's own look", kName, why);
        }
        return;
    }
    if (!steady::LooksLikeSet(set)) return;
    const int wrote = ApplyRed(set, g_recipe, w);
    if (!g_redWriting || now >= g_nextRedLog || why != g_redWhy) {
        g_nextRedLog = now + 1000;
        g_redWhy = why;
        if (g_now.everywhere)
            Log("%s: red %.2f (target %.2f; everywhere; %d of %zu written)", kName, w,
                target * g_now.strength, wrote, g_recipe.size());
        else
            Log("%s: red %.2f (target %.2f; %s; nearest occupied camp %s %.0f m; %d of %zu written)",
                kName, w, target * g_now.strength, why,
                fortress::KindName(g_campKind.load(std::memory_order_relaxed)), campM, wrote,
                g_recipe.size());
    }
    g_redWriting = true;
}

}  // namespace tsv::legendsworld
