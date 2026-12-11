#include "game/FightBlurGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/FightBlur.h"
#include "game/RoomMove.h"
#include "game/SteadyRender.h"

// The game's fight-start smear (FightBlur.h has the rules and the static notes).
namespace tsv::fightblur {
namespace {

constexpr const char* kName = "fight blur";
constexpr uint64_t kPlayFreshMs = 500;  // no image of play this long: a menu or a load
constexpr int kMostOwners = 2;          // the sets watched (the first two owners seen)
constexpr int kMostLogged = 16;         // changes logged a window

std::mutex g_lock;
combatfx::Settings g_settings;
std::atomic<uint32_t> g_version{0};
std::atomic<uint64_t> g_playAt{0};

// The game's thread only.
uint32_t g_seenVersion = 0;
combatfx::Settings g_now;
int g_namesOk = 0;  // 0 not yet, 1 match, -1 not (nothing is written)
bool g_holdSaid = false;
bool g_wasHolding = false;
uint64_t g_holdWrites = 0;
Runs g_runs;
uintptr_t g_owners[kMostOwners] = {};
Watch* g_watches[kMostOwners] = {};
uint64_t g_otherOwners = 0;

const char* NameOf(int id) {
    static const char* const* table = nullptr;
    static bool checked = false;
    if (!checked) {
        checked = true;
        __try {
            const auto* t = reinterpret_cast<const char* const*>(
                reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + steady::kNamesTable);
            if (t[0] && std::strcmp(t[0], "EXPOSURE") == 0) table = t;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            table = nullptr;
        }
    }
    return table && id >= 0 && id < steady::kCount && table[id] ? table[id] : "?";
}

bool NamesMatch() {
    for (int i = 0; i < 2; ++i) {
        if (std::strcmp(NameOf(kHeldIds[i]), kHeldNames[i]) != 0) {
            Log("%s: parameter %d is not %s in this exe: the game's blur is left as it is", kName,
                kHeldIds[i], kHeldNames[i]);
            return false;
        }
    }
    return true;
}

Watch* WatchFor(uintptr_t owner) {
    for (int i = 0; i < kMostOwners; ++i) {
        if (g_owners[i] == owner) return g_watches[i];
        if (!g_owners[i]) {
            g_owners[i] = owner;
            g_watches[i] = new Watch();
            return g_watches[i];
        }
    }
    if (++g_otherOwners == 1) Log("%s: watch: a third blended set at %p is not watched", kName,
                                  reinterpret_cast<void*>(owner));
    return nullptr;
}

void LogReport(uintptr_t owner, const Report& r, bool holding) {
    Log("%s: watch %d (set %p): a fight's start, the game's own values from %d ms before to %d ms "
        "after (%d samples): %zu parameters moved; RADIAL_BLUR %s%s",
        kName, r.window, reinterpret_cast<void*>(owner), -r.baseMs, kAfterMs, r.blends,
        r.changes.size(), r.radialMoved ? "MOVED" : "did not move",
        r.radialMoved ? (holding ? " (held at 0 in the headset)" : " (not held: keep_blur, or not VR play)")
                      : "");
    int logged = 0;
    for (const Change& c : r.changes) {
        if (logged++ >= kMostLogged) break;
        Log("%s: watch %d: %s%s%d %.4g -> %.4g (at %+d ms; moved %+d to %+d ms; end %.4g%s)", kName,
            r.window, NameOf(c.id), c.component ? "." : "", c.component, c.base, c.peak, c.peakMs,
            c.firstMs, c.lastMs, c.end, c.back ? ", back: rose and fell" : "");
    }
    if (r.changes.size() > static_cast<size_t>(kMostLogged))
        Log("%s: watch %d: and %zu more", kName, r.window, r.changes.size() - kMostLogged);
    // The strength's course, at 100 ms steps from -1.5 s.
    std::string course;
    char part[32];
    for (int i = 0; i < kCourseSlots; ++i) {
        if (std::isnan(r.course[i])) continue;
        std::snprintf(part, sizeof(part), " %+d:%.3g", i * kCourseStepMs - kBeforeMs, r.course[i]);
        course += part;
    }
    Log("%s: watch %d: RADIAL_BLUR_STRENGTH by ms from the rise:%s", kName, r.window,
        course.empty() ? " (not a Float here)" : course.c_str());
}

}  // namespace

void SetSettings(const combatfx::Settings& settings) {
    std::lock_guard<std::mutex> lock(g_lock);
    const bool changed = g_version.load() == 0 || settings.on != g_settings.on ||
                         settings.keepBlur != g_settings.keepBlur ||
                         settings.blurWatch != g_settings.blurWatch;
    g_settings = settings;
    if (!changed) return;
    g_version.fetch_add(1);
    if (!settings.on)
        Log("%s: the game's fight-start blur as it is (%s); watch %d fight starts", kName,
            settings.noFile ? "no_combat_fx.txt" : "the pulse is off", settings.blurWatch);
    else if (settings.keepBlur)
        Log("%s: the game's fight-start blur as it is (combat_fx.txt keep_blur); watch %d fight "
            "starts", kName, settings.blurWatch);
    else
        Log("%s: the game's radial blur (RADIAL_BLUR_STRENGTH, _MAX) held at 0 in VR play, not in "
            "cutscenes (combat_fx.txt keep_blur brings it back); watch %d fight starts", kName,
            settings.blurWatch);
}

void NoteImage(bool gameplay, bool menu) {
    if (gameplay && !menu) g_playAt.store(GetTickCount64(), std::memory_order_relaxed);
}

void OnBlend(uintptr_t owner, uint8_t* set, bool cutscene, bool vr) {
    const uint32_t version = g_version.load(std::memory_order_acquire);
    if (version == 0) return;  // no settings read yet
    if (version != g_seenVersion) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_now = g_settings;
        g_seenVersion = version;
    }
    if (g_namesOk == 0) g_namesOk = NamesMatch() ? 1 : -1;
    if (g_namesOk < 0) return;
    const uint64_t now = GetTickCount64();
    const uint64_t playAt = g_playAt.load(std::memory_order_relaxed);
    const bool play = playAt != 0 && now - playAt <= kPlayFreshMs && !cutscene;
    const bool holding = Hold(g_now, vr, cutscene, play);
    // The watch: the game's own set, before anything of the mod's is written.
    if (Watch* watch = WatchFor(owner)) {
        watch->SetBudget(g_now.blurWatch);
        Report report;
        if (watch->Update(set, now, roommove::GameFight(), play, &report)) {
            LogReport(owner, report, holding);
            if (report.radialMoved)
                Log("%s: watch: the radial blur moved with the fight: no more watches this session",
                    kName);
        }
    }
    const bool first = owner == g_owners[0];
    if (first) {
        float game[2];
        ReadHeld(set, game);
        const RunEvent e = g_runs.Update(game, holding, now);
        if (e.kind == RunEvent::Started) {
            Log("%s: the game's radial blur starts (strength %.3g, max %.3g)%s", kName, game[0],
                game[1], holding ? ": held at 0" : ": left as it is");
        } else if (e.kind == RunEvent::Ended) {
            Log("%s: the game's radial blur ends after %llu ms (peak strength %.3g, max %.3g; %s)",
                kName, static_cast<unsigned long long>(e.ms), e.peak[0], e.peak[1],
                e.held ? "held at 0 all along" : "not held all along");
        } else if (e.kind == RunEvent::Steady) {
            Log("%s: the game's radial blur has been on for %llu ms (strength peak %.3g): its "
                "resting value here, not a fight's", kName, static_cast<unsigned long long>(e.ms),
                e.peak[0]);
        }
    }
    if (holding) {
        g_holdWrites += static_cast<uint64_t>(HoldAtZero(set));
        if (!g_holdSaid) {
            g_holdSaid = true;
            float game[2];
            ReadHeld(set, game);
            if (std::isnan(game[0]) || std::isnan(game[1]))
                Log("%s: RADIAL_BLUR_STRENGTH or _MAX is not a Float in the set: not held", kName);
            else
                Log("%s: holding the radial blur at 0 in play (first blend held)", kName);
        }
    }
    if (first && g_wasHolding != holding) {
        g_wasHolding = holding;
        Log("%s: %s (%llu writes so far)", kName,
            holding ? "held at 0 from now (VR play)" : "the game's own again (a cutscene, a menu, "
                                                      "keep_blur or not VR)",
            static_cast<unsigned long long>(g_holdWrites));
    }
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "fightblur"; }
    void OnImage(const feature::ImageCtx& c) override {
        fightblur::NoteImage(c.gameplay, c.menu);
    }
    // First, while the set is the game's own; the watch reads it, then RADIAL_BLUR_STRENGTH
    // and _MAX are held at 0 in VR play.
    void OnBlendFirst(const feature::BlendCtx& c) override {
        fightblur::OnBlend(c.owner, c.set, c.cutscene, c.xrActive);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // combat_fx.txt, no_combat_fx.txt: the game's fight-start blur held at 0 in VR play
        // unless "keep_blur" (FightBlur.h); the pulse itself is the XR thread's (CombatFx.h).
        {
            std::ifstream file(v.Dir() + L"combat_fx.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            const bool noFx = GetFileAttributesW((v.Dir() + L"no_combat_fx.txt").c_str()) !=
                              INVALID_FILE_ATTRIBUTES;
            fightblur::SetSettings(combatfx::Parse(exists, text, noFx));
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::fightblur
