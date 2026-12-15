#include "game/LegendsWorldGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <vector>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/AnimalKind.h"
#include "game/Fortress.h"
#include "game/LegendsWorld.h"
#include "game/MushinStormGame.h"
#include "game/OccupationGame.h"
#include "game/SpawnSystem.h"
#include "game/SteadyRender.h"
#include "game/WorldLookGame.h"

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

// The Oni and the camps (NoteImage, once a second; read by OnBlend).
constexpr uint32_t kCampReadMs = 1000;
constexpr uint64_t kPlayFreshMs = 500;  // no image of play this long: a menu or a load
constexpr int kMostOni = 96;
constexpr int kMostCamps = 256;
constexpr float kMostCensusCm = 40000.0f;  // the census of the Oni near Jin: 400 m at most
std::atomic<bool> g_wantCamps{false};   // red on and not everywhere
std::atomic<uint64_t> g_playAt{0};      // the last image of play (ms)
std::atomic<float> g_campM{-1.0f};      // the nearest occupied camp, flat metres (-1: none)
std::atomic<int32_t> g_campKind{-1};
std::atomic<float> g_oniM{-1.0f};       // the nearest live Oni (-1: none)
std::atomic<int32_t> g_oniArchetype{-1};
std::atomic<int> g_oniCount{0};         // live Oni known near Jin
std::atomic<float> g_oniCampM{-1.0f};   // the nearest occupied camp with a live Oni in it
std::atomic<int32_t> g_oniCampKind{-1};
std::atomic<int> g_oniInCamp{0};
std::atomic<bool> g_oniAhead{false};    // a live Oni ahead of the head, within far
std::atomic<float> g_eyeX{0.0f}, g_eyeY{0.0f}, g_yaw{0.0f};
std::atomic<uint64_t> g_viewAt{0};
RedWhy g_lastWhy = RedWhy::None;  // OnBlend's last pick (the transitions' log)
uint64_t g_nextCampRead = 0;
uint64_t g_campKey = 0, g_oniCampKey = 0;
int g_oniSaid = -1;     // the Oni count last logged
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
    worldlook::NoteUser(1, s.on && s.red);
    g_version.fetch_add(1, std::memory_order_release);
    if (!s.on) {
        if (exists) Log("%s: off", kName);
        return;
    }
    char red[320] = "off";
    if (s.red) {
        std::snprintf(red, sizeof(red),
                      "on (%s; near %.0f m, far %.0f m; a camp is Oni-held with an Oni within %.0f m; "
                      "strength %.2f; saturation %.2f; ease %.1f s; %zu override(s))",
                      s.everywhere ? "everywhere (a test word)"
                      : s.camps    ? "near live Oni, Oni-held camps and any occupied camp (camps)"
                                   : "near live Oni and Oni-held camps",
                      s.nearM, s.farM, s.campRadiusM, s.strength, s.saturation, s.easeMs / 1000.0,
                      s.overrides.size());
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
    const bool jinRead = hero && occupation::PlaceOf(hero, jin);
    // The occupied camps (fortress kinds), their flat places in metres.
    static float camps[kMostCamps][2];
    static int32_t campKind[kMostCamps];
    static uint64_t campKey[kMostCamps];
    int campCount = 0;
    if (!occupation::ReadLocations(&locations, &bad)) {
        why = "the map locations could not be read (the game's code, or the world is not ready)";
    } else if (occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) {
        why = "the map locations do not read as this build's";
    } else if (!jinRead) {
        why = "Jin's place did not read";
    } else {
        // The fortress kinds fortress.txt uses by default (Fortress.h DefaultFortKind), occupied.
        for (const occupation::Location& l : locations) {
            if (l.classId != 0x116 || !fortress::DefaultFortKind(l.kind) || !l.posRead ||
                !l.occupiedRead || l.occupied != 1)
                continue;
            const float m = fortress::FlatMeters(l.pos, jin);
            const occupation::Task& t = l.task[occupation::kOccupied];
            if (bestM < 0.0f || m < bestM) {
                bestM = m;
                bestKind = l.kind;
                bestKey = t.set ? t.id : 0;
            }
            if (campCount < kMostCamps) {
                camps[campCount][0] = l.pos[0] / 100.0f;
                camps[campCount][1] = l.pos[1] / 100.0f;
                campKind[campCount] = l.kind;
                campKey[campCount] = t.set ? t.id : 0;
                ++campCount;
            }
        }
    }
    if (why != g_campWhy) {
        g_campWhy = why;
        if (!why.empty()) Log("%s: red: no camps: %s (the live Oni still count)", kName, why.c_str());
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
    // The live Oni near Jin: any person of an Oni archetype the world has near him (the census),
    // and the spawn system's Oni members that appeared (one each), flat metres.
    static float oni[kMostOni][2];
    static int32_t oniKind[kMostOni];
    static uintptr_t oniWho[kMostOni];
    int oniCount = 0;
    if (jinRead) {
        const float jinFlat[2] = {jin[0] / 100.0f, jin[1] / 100.0f};
        float census = (g_now.farM + g_now.campRadiusM) * 100.0f;
        if (census > kMostCensusCm) census = kMostCensusCm;
        static debugtools::NearFoe foes[kMostOni];
        const int n = debugtools::AllFoesNear(foes, kMostOni, census, nullptr);
        for (int i = 0; i < n && oniCount < kMostOni; ++i) {
            if (!spawnsys::OniArchetype(foes[i].archetype)) continue;
            if (spawnsys::IsAllyPerson(foes[i].who)) continue;  // a clone of an Oni: Jin's side
            oni[oniCount][0] = jinFlat[0] + foes[i].dx / 100.0f;
            oni[oniCount][1] = jinFlat[1] + foes[i].dy / 100.0f;
            oniKind[oniCount] = foes[i].archetype;
            oniWho[oniCount++] = foes[i].who;
        }
        static uintptr_t ours[kMostOni];
        static float oursAt[kMostOni][3];
        const int m = spawnsys::OniPeople(ours, oursAt, kMostOni);
        for (int i = 0; i < m && oniCount < kMostOni; ++i) {
            bool known = false;
            for (int k = 0; k < oniCount && !known; ++k) known = oniWho[k] == ours[i];
            if (known) continue;
            oni[oniCount][0] = oursAt[i][0] / 100.0f;
            oni[oniCount][1] = oursAt[i][1] / 100.0f;
            oniKind[oniCount] = -1;
            oniWho[oniCount++] = ours[i];
        }
        bool ahead = false;
        const uint64_t viewAt = g_viewAt.load(std::memory_order_relaxed);
        if (viewAt && now - viewAt < kPlayFreshMs) {
            const float eyeFlat[2] = {g_eyeX.load(std::memory_order_relaxed) / 100.0f,
                                      g_eyeY.load(std::memory_order_relaxed) / 100.0f};
            const float yaw = g_yaw.load(std::memory_order_relaxed);
            for (int i = 0; i < oniCount && !ahead; ++i) ahead = Ahead(eyeFlat, yaw, oni[i], g_now.farM);
        }
        g_oniAhead.store(ahead, std::memory_order_relaxed);
        int nearest = -1, camp = -1, inCamp = 0;
        const float oniM = NearestM(oni, oniCount, jinFlat, &nearest);
        const float oniCampM =
            NearestOniCampM(camps, campCount, oni, oniCount, jinFlat, g_now.campRadiusM, &camp, &inCamp);
        g_oniM.store(oniM, std::memory_order_relaxed);
        g_oniArchetype.store(nearest >= 0 ? oniKind[nearest] : -1, std::memory_order_relaxed);
        g_oniCount.store(oniCount, std::memory_order_relaxed);
        g_oniCampM.store(oniCampM, std::memory_order_relaxed);
        g_oniCampKind.store(camp >= 0 ? campKind[camp] : -1, std::memory_order_relaxed);
        g_oniInCamp.store(inCamp, std::memory_order_relaxed);
        const uint64_t key = camp >= 0 ? (campKey[camp] ? campKey[camp] : 1) : 0;
        if (key != g_oniCampKey) {
            g_oniCampKey = key;
            if (camp >= 0)
                Log("%s: red: an Oni-held camp: %s 0x%016llX, %.0f m from Jin, %d live Oni within "
                    "%.0f m of it",
                    kName, fortress::KindName(campKind[camp]),
                    static_cast<unsigned long long>(campKey[camp]), oniCampM, inCamp,
                    static_cast<double>(g_now.campRadiusM));
            else
                Log("%s: red: no Oni-held camp near", kName);
        }
        if (oniCount != g_oniSaid && (oniCount == 0 || g_oniSaid <= 0)) {
            if (oniCount)
                Log("%s: red: %d live Oni within %.0f m, the nearest %s %.0f m", kName, oniCount,
                    static_cast<double>(census) / 100.0,
                    nearest >= 0 && oniKind[nearest] >= 0 ? animal::Name(oniKind[nearest]) : "(one of the mod's)",
                    oniM);
            else if (g_oniSaid > 0)
                Log("%s: red: no live Oni near", kName);
        }
        g_oniSaid = oniCount;
    }
}

void NoteView(const float eye[3], float yaw) {
    if (!eye || !std::isfinite(eye[0]) || !std::isfinite(yaw)) return;
    g_eyeX.store(eye[0], std::memory_order_relaxed);
    g_eyeY.store(eye[1], std::memory_order_relaxed);
    g_yaw.store(yaw, std::memory_order_relaxed);
    g_viewAt.store(GetTickCount64(), std::memory_order_relaxed);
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
    const float oniM = g_oniM.load(std::memory_order_relaxed);
    const float oniCampM = g_oniCampM.load(std::memory_order_relaxed);
    const bool ahead = g_oniAhead.load(std::memory_order_relaxed);
    const RedPick pick = RedFor(g_now.everywhere, g_now.camps, oniM, oniCampM, campM, g_now.nearM,
                                g_now.farM, ahead);
    // The transitions (the owner: down to 0 when the Oni are defeated, up again facing Oni).
    if (pick.why != g_lastWhy && !g_now.everywhere) {
        const bool wasOni = g_lastWhy == RedWhy::Oni || g_lastWhy == RedWhy::OniCamp;
        const bool isOni = pick.why == RedWhy::Oni || pick.why == RedWhy::OniCamp;
        if (wasOni && pick.why == RedWhy::None) {
            const int left = g_oniCount.load(std::memory_order_relaxed);
            if (left == 0)
                Log("%s: red: the last Oni near is down: to 0 in %.1f s", kName, g_now.fallMs / 1000.0);
            else
                Log("%s: red: no Oni near now (%d beyond %.0f m): to 0 in %.1f s", kName, left,
                    static_cast<double>(g_now.farM), g_now.fallMs / 1000.0);
        } else if (isOni && !wasOni) {
            if (ahead)
                Log("%s: red: Oni ahead: to %.2f", kName, static_cast<double>(pick.target * g_now.strength));
            else
                Log("%s: red: %s %.0f m: to %.2f", kName, RedWhyName(pick.why),
                    static_cast<double>(pick.distM), static_cast<double>(pick.target * g_now.strength));
        }
        g_lastWhy = pick.why;
    }
    float target = pick.target;
    const char* why = RedWhyName(pick.why);
    if (!play) {
        target = 0.0f;
        why = "a menu or a load";
    }
    if (storm) {
        target = 0.0f;
        why = "Mushin's storm";
    }
    if (cutscene) why = "a cutscene";
    // The world look's gate (WorldLook.h): closed in the prologue, the title, a cutscene or a
    // load, the red drops at once, as in a cutscene (the blend writes the set afresh each time,
    // so the game's own look is back with the next blend).
    const bool gated = !worldlook::Allowed();
    if (gated) {
        target = 0.0f;
        why = worldlook::WhyNow();
    }
    const float w = g_ease.Step(target, now,
                                EaseMsFor(target, g_ease.w, pick.why, g_now.easeMs, g_now.fallMs),
                                cutscene || gated) *
                    g_now.strength;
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
        if (pick.why == RedWhy::Oni && why == RedWhyName(pick.why)) {
            const int32_t a = g_oniArchetype.load(std::memory_order_relaxed);
            Log("%s: red %.2f (target %.2f; %s: %s %.0f m, %d live Oni near; %d of %zu written)",
                kName, w, target * g_now.strength, why, a >= 0 ? animal::Name(a) : "one of the mod's",
                static_cast<double>(pick.distM), g_oniCount.load(std::memory_order_relaxed), wrote,
                g_recipe.size());
        } else if (pick.why == RedWhy::OniCamp && why == RedWhyName(pick.why)) {
            Log("%s: red %.2f (target %.2f; %s: %s %.0f m, %d live Oni in it; %d of %zu written)",
                kName, w, target * g_now.strength, why,
                fortress::KindName(g_oniCampKind.load(std::memory_order_relaxed)),
                static_cast<double>(pick.distM), g_oniInCamp.load(std::memory_order_relaxed), wrote,
                g_recipe.size());
        } else if (pick.why == RedWhy::Camp && why == RedWhyName(pick.why)) {
            Log("%s: red %.2f (target %.2f; %s: %s %.0f m (the `camps` test word); %d of %zu written)",
                kName, w, target * g_now.strength, why,
                fortress::KindName(g_campKind.load(std::memory_order_relaxed)), campM, wrote,
                g_recipe.size());
        } else {
            Log("%s: red %.2f (target %.2f; %s; %d of %zu written)", kName, w,
                target * g_now.strength, why, wrote, g_recipe.size());
        }
    }
    g_redWriting = true;
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "legendsworld"; }
    std::wstring_view Switch() const override { return L"legends_world.txt"; }
    void OnImage(const feature::ImageCtx& c) override {
        legendsworld::NoteImage(c.gameplay, c.menu);
    }
    // The probe logs the look's parameters, then the Legends red is written near Oni-held
    // camps (none in a cutscene, a menu, or while the storm writes); after the storm's writes,
    // before steady render's pins.
    void OnBlend(const feature::BlendCtx& c) override {
        legendsworld::OnBlend(c.set, c.cutscene);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // legends_world.txt: Legends' world look (LegendsWorld.h): "probe" (read only) and "red"
        // (the Legends red near Oni-held camps).
        {
            switches::Stream file(v.Dir(), L"legends_world.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            legendsworld::SetSettings(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::legendsworld
