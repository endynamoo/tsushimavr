#include "game/SpiritGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/ChiHomuraGame.h"
#include "game/GamePiecesGame.h"
#include "game/IntroHorde.h"
#include "game/JinState.h"
#include "game/NativeDrop.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/StoryProbeGame.h"
#include "game/StoryStampGame.h"
#include "game/WorldLook.h"
#include "game/PsysIndexGame.h"
#include "xr/Fade.h"
#include "xr/HeadTracking.h"

// The vengeful spirit, the game's side (SpiritGame.h; the rules in Spirit.h; the research in
// docs/SPIRIT-RESPAWN.md).
namespace tsv::spirit {
namespace {

// --- The game's code (docs/SPIRIT-RESPAWN.md section 3, [static]) -------------------------------
enum PieceId : int { kCost, kWindow, kSelfRevive, kPieceCount };
constexpr pieces::Piece kPieces[kPieceCount] = {
    // The revive's cost, +0x8E6E60(hero): {1, 2, 3, 3}[difficulty] times stat 98 when set.
    {"the revive's cost", 0x8E6E60,
     "40 53 48 83 EC 30 48 8B D9 0F 29 74 24 20 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 63 D0 48 8B "
     "CB 48 8D 05 ?? ?? ?? ?? F3 0F 10 34 90 E8 ?? ?? ?? ?? F3 0F 10 83 30 45 00 00"},
    // The down's end (+0x8FB990): downed (life state 2), then WoundedHeal, then Resolve >= cost:
    // 10 s to revive, else 3.5 s.
    {"the down's end (the revive offered)", 0x8FB9B4,
     "83 BB FC 3D 00 00 02 0F 85 ?? ?? ?? ?? 48 BA EF 89 BD 5C A4 27 7D F1 48 8B CB E8"},
    // The revive self's time (+0x8FBAB0): downed, then WoundedHeal, then Resolve >= cost: 1.75 s.
    {"the revive self's time", 0x8FBAD0,
     "83 BB FC 3D 00 00 02 75 ?? 38 83 6C 48 00 00 75 ?? BA 8C 00 00 00 48 8B CB E8"},
};

constexpr uintptr_t kPlace = 0x180;     // a person's feet, the world (cm)
constexpr uintptr_t kResolve = 0x43A4;  // Jin's Resolve (InfiniteResolve.h)
constexpr uint64_t kGraphReadMs = 1000;
constexpr uint64_t kGraphFreshMs = 120000;  // a read this old still says where the story is
constexpr float kBombLift = 30.0f;          // cm above his feet

uintptr_t g_base = 0;
pieces::Found g_found[kPieceCount];
safetyhook::InlineHook g_costHook;
std::atomic<bool> g_hooked{false};

std::mutex g_lock;
Settings g_settings;  // g_lock
std::atomic<bool> g_on{false};

// Read by the hook and the hub's give-backs (any thread).
std::atomic<bool> g_final{false};   // the revive refused now
std::atomic<bool> g_keep{false};    // hard: the dropped weapons stay
std::atomic<uintptr_t> g_jin{0};
std::atomic<uint32_t> g_refused{0};
std::atomic<float> g_gameCost{0.0f};

// Listeners (OnDeath).
constexpr int kMostListeners = 8;
std::atomic<DeathListener> g_listeners[kMostListeners] = {};

// The game's thread only.
DeathWatch g_death;
DeathMemory g_memory;
SpawnWatch g_spawns;
nativedrop::TravelWatch g_travel;
GateWhy g_gate = GateWhy::Unknown;
GateWhy g_gateSaid = GateWhy::Open;
bool g_gateLogged = false;
uint64_t g_nextGraphRead = 0;
uint64_t g_graphReadAt = 0;
bool g_title = false;
bool g_prologue = false;
bool g_wasSpiritDone = false;
uint32_t g_refusedSaid = 0;

// The smoke, asked on the image, played on the blend (psys) or the body (bomb).
Why g_psysAsk = Why::None;
uint64_t g_psysAskAt = 0;
Why g_bombAsk = Why::None;
const char* g_bombAfter = "";  // why the bomb (for the log)
struct Held {
    uintptr_t object = 0;
    bool kept = false;
    uint64_t at = 0;
};
Held g_held[4];

bool Read(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t JinNow(uintptr_t fromHub) {
    if (fromHub) return fromHub;
    uintptr_t jin = 0;
    return g_base && Read(g_base + horde::kLocalHero, &jin, sizeof(jin)) && jin >= 0x10000 ? jin : 0;
}

// The hook: the revive's cost, raised past any Resolve for Jin while death is final.
float OnReviveCost(uintptr_t hero) {
    const float cost = g_costHook.call<float>(hero);
    if (!g_final.load(std::memory_order_relaxed) || hero != g_jin.load(std::memory_order_relaxed)) {
        return cost;
    }
    g_gameCost.store(cost, std::memory_order_relaxed);
    g_refused.fetch_add(1, std::memory_order_relaxed);
    return ReviveCost(cost, true);
}

void Publish(DeathEvent e, uintptr_t jin) {
    for (auto& slot : g_listeners) {
        const DeathListener l = slot.load(std::memory_order_acquire);
        if (l) l(e, jin);
    }
}

// Once a second while wanted: the title, and whether a prologue mission is Active.
void ReadStory(uint64_t now) {
    if (now < g_nextGraphRead) return;
    g_nextGraphRead = now + kGraphReadMs;
    if (!storyprobe::ReadsAllowed() || !storyprobe::GraphFound()) return;
    g_title = storyprobe::InTitleWorld();
    if (g_title) {
        g_prologue = false;
        g_graphReadAt = now;
        return;
    }
    static std::vector<storyprobe::TaskState> tasks;
    if (!storyprobe::ReadGraph(&tasks)) return;
    bool active = false;
    std::vector<int16_t> seen;
    for (const storyprobe::TaskState& t : tasks) {
        if (!t.id || t.slot < 0 || t.graph != worldlook::kActive) continue;
        bool known = false;
        for (int16_t s : seen) known = known || s == t.slot;
        if (known) continue;
        seen.push_back(t.slot);
        if (worldlook::ActivePrologue(storyprobe::MissionOfSlot(t.slot), t.graph) >= 0) {
            active = true;
            break;
        }
    }
    g_prologue = active;
    g_graphReadAt = now;
}

void AskSmoke(const Settings& s, Why why, uint64_t now) {
    if (s.smoke == SmokeWay::Off) {
        Log("%s: %s: no smoke (spirit.txt `smoke off`)", kName, WhyName(why));
        return;
    }
    if (s.smoke == SmokeWay::Bomb) {
        g_bombAsk = why;
        g_bombAfter = "spirit.txt `smoke bomb`";
        return;
    }
    g_psysAsk = why;
    g_psysAskAt = now;
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    const bool all = pieces::FindAll(kName, kPieces, kPieceCount, g_found);
    if (!all) {
        Log("%s: the revive's code NOT found (another build?): death is not made final (the game's "
            "revive stands); the smoke and hard mode still work",
            kName);
        return;
    }
    g_costHook = safetyhook::create_inline(reinterpret_cast<void*>(base + g_found[kCost].at),
                                           reinterpret_cast<void*>(&OnReviveCost));
    g_hooked.store(static_cast<bool>(g_costHook), std::memory_order_relaxed);
    Log("%s: the revive's cost +0x%X and both offers (the down's end +0x%X, the revive self +0x%X) "
        "found: %s",
        kName, g_found[kCost].at, g_found[kWindow].at, g_found[kSelfRevive].at,
        g_costHook ? "hooked (with final_death, the revive is never offered after the spirit start)"
                   : "the hook FAILED: the game's revive stands");
    // The smoke's names are wanted by the global scan from its first pass.
    uint64_t keys[8];
    const char* names[8];
    const int n = SmokeKeys(Settings{}, keys, names, 8);
    for (int i = 0; i < n; ++i) psysindex::Want(keys[i]);
}

void Remove() {
    g_final.store(false, std::memory_order_relaxed);
    g_keep.store(false, std::memory_order_relaxed);
    g_costHook = {};
    g_hooked.store(false, std::memory_order_relaxed);
}

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"spirit.txt", &present);
    int bad = 0;
    const Settings s = Parse(present, text, &bad);
    bool changed = false;
    {
        std::lock_guard lock(g_lock);
        changed = !(s == g_settings);
        g_settings = s;
    }
    g_on.store(s.on, std::memory_order_relaxed);
    if (!s.on) {
        g_final.store(false, std::memory_order_relaxed);
        g_keep.store(false, std::memory_order_relaxed);
    }
    if (changed && (s.on || present)) {
        Log("%s: spirit.txt %s: smoke %s%s%s at every spawn after the spirit start%s; final death "
            "%s%s; hard %s (the weapons dropped at a death %s); smoke %d ms after play settles%s%s",
            kName, s.on ? "ON" : "off", SmokeWayName(s.smoke), s.key ? " (effect " : "",
            s.key ? s.keyName.c_str() : "", s.key ? " first)" : "",
            s.finalDeath ? "ON" : "off",
            s.finalDeath && !g_hooked.load(std::memory_order_relaxed) ? " (but the revive's code was not hooked)" : "",
            s.hard ? "ON" : "off", s.hard ? "stay where they fell" : "are given back",
            s.delayMs, s.wake ? "; the wake on the shore too" : "", s.anytime ? "; ANYTIME: no gate (tests)" : "");
        if (bad) Log("%s: spirit.txt: %d word(s) not known (ignored)", kName, bad);
    }
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

void NoteImage(const feature::ImageCtx& image) {
    const uint64_t now = GetTickCount64();
    if (!g_on.load(std::memory_order_relaxed)) {
        g_final.store(false, std::memory_order_relaxed);
        g_keep.store(false, std::memory_order_relaxed);
        return;
    }
    const Settings s = Current();
    const uintptr_t jin = JinNow(image.jin);
    // The hook compares the cost's hero with the game's own local hero (+0x34DBC30), as read.
    g_jin.store(JinNow(0), std::memory_order_relaxed);

    // The gate.
    ReadStory(now);
    GateIn gin;
    gin.spiritStartDone = storystamp::SpiritStartDone();
    gin.graphKnown = g_graphReadAt && now - g_graphReadAt <= kGraphFreshMs;
    gin.title = g_title && gin.graphKnown;
    gin.prologueActive = g_prologue;
    gin.anytime = s.anytime;
    g_gate = Gate(gin);
    if (!g_gateLogged || g_gate != g_gateSaid) {
        Log("%s: the gate is %s%s", kName, GateWhyName(g_gate),
            g_gate == GateWhy::Open ? ": the smoke at each spawn, the death final"
                                    : ": no smoke, the game's own revive");
        g_gateSaid = g_gate;
        g_gateLogged = true;
    }
    const bool open = g_gate == GateWhy::Open;
    if (gin.title) g_memory.Forget();
    g_final.store(open && s.finalDeath && g_hooked.load(std::memory_order_relaxed), std::memory_order_relaxed);

    // Jin's life: the death event, and what final death refused.
    bool healthRead = false, lifeRead = false;
    float health = 0.0f;
    int32_t life = -1;
    realhit::JinState(&healthRead, &health, &lifeRead, &life);
    const Life lifeNow = jin ? LifeOf(lifeRead, life, healthRead, health) : Life::Unknown;
    const DeathEvent e = g_death.Update(lifeNow);
    if (e != DeathEvent::None) {
        if (e == DeathEvent::Died) g_memory.Died(now);
        const bool final = g_final.load(std::memory_order_relaxed);
        switch (e) {
            case DeathEvent::Downed:
                Log("%s: Jin is DOWN%s", kName,
                    final ? ": death is final (the game's revive will not be offered; the down ends "
                            "in about 3.5 s)"
                          : open ? " (final_death off: the game's revive stands)"
                                 : " (the gate is closed: the game's revive stands)");
                break;
            case DeathEvent::Died:
                Log("%s: Jin DIED%s%s", kName, final ? ": no getting back up" : "",
                    s.hard && open ? "; hard: the weapons he dropped stay where they fell" : "");
                break;
            case DeathEvent::GotUp:
                Log("%s: %s", kName,
                    final ? "death is final, yet Jin GOT UP from the down (a revive the hook did not "
                            "refuse: look at the lines before)"
                          : "Jin got up from the down (the game's revive)");
                break;
            case DeathEvent::Back:
                Log("%s: Jin is alive again after his death (the respawn)", kName);
                break;
            case DeathEvent::None:
                break;
        }
        Publish(e, jin);
    }
    const uint32_t refused = g_refused.load(std::memory_order_relaxed);
    if (refused != g_refusedSaid && lifeNow != Life::Alive) {
        float resolve = 0.0f;
        const bool known = jin && Read(jin + kResolve, &resolve, sizeof(resolve));
        Log("%s: death is final: the game's revive refused (it costs %.1f Resolve, Jin has %.1f%s; asked "
            "%u time(s)): no \"spend Resolve to revive\", no revive self",
            kName, g_gameCost.load(std::memory_order_relaxed), known ? resolve : -1.0f,
            known ? "" : " (not read)", refused - g_refusedSaid);
        g_refusedSaid = refused;
    } else if (lifeNow == Life::Alive) {
        g_refusedSaid = refused;  // the cost is asked only while downed
    }

    // Hard mode's memory of the death.
    g_keep.store(KeepWeapons(s.hard, open, g_memory.Pending(now)), std::memory_order_relaxed);

    // The spawns.
    int32_t clock = 0;
    bool restart = false, travelled = false;
    if (g_base && Read(g_base + nativedrop::kClockOffset, &clock, sizeof(clock)) && image.gameplay) {
        const nativedrop::Moved m = g_travel.Update(clock, now, xr::StartPressTick(), xr::YPressTick());
        restart = m != nativedrop::Moved::No;
        travelled = m == nativedrop::Moved::Travelled;
    }
    const bool spiritDone = gin.spiritStartDone;
    SpawnIn in;
    in.now = now;
    in.jin = jin;
    in.play = image.gameplay;
    in.scene = image.cutscene || image.menu;
    in.black = g_spawns.pending() != Why::None && fade::Now() > 0.5f;
    in.alive = lifeNow == Life::Alive;
    in.dead = lifeNow == Life::Dead || lifeNow == Life::Downed;
    in.restart = restart;
    in.travelled = travelled;
    in.wake = s.wake && spiritDone && !g_wasSpiritDone;
    in.delayMs = s.delayMs;
    g_wasSpiritDone = spiritDone;
    const Why why = g_spawns.Update(in);
    if (g_spawns.TakeDropped()) {
        Log("%s: a spawn waited %llu s for play to settle and was dropped (no smoke)", kName,
            static_cast<unsigned long long>(kMostPendingMs / 1000));
    }
    if (why == Why::None) return;
    if (why == Why::Death || why == Why::Load) g_memory.Spawned(now);
    if (!open) {
        Log("%s: Jin spawned (%s): no smoke, the gate is %s", kName, WhyName(why), GateWhyName(g_gate));
        return;
    }
    AskSmoke(s, why, now);
}

void GameTick() {
    const uint64_t now = GetTickCount64();
    // The started ones let go once they played.
    for (Held& h : g_held) {
        if (h.object && now - h.at >= kPsysHoldMs) {
            chihomura::PsysLetGo(h.object, h.kept);
            h = Held{};
        }
    }
    if (g_psysAsk == Why::None) return;
    const Why why = g_psysAsk;
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    const Settings s = Current();
    uint64_t keys[8];
    const char* names[8];
    const int n = SmokeKeys(s, keys, names, 8);
    PsysResult result = PsysResult::NotFound;
    char where[256] = "";
    for (int i = 0; i < n && jin; ++i) {
        uintptr_t object = 0;
        bool kept = false;
        char text[192] = "";
        const int r = chihomura::PsysPlayOnce(jin, jin, keys[i], &object, &kept, text, sizeof(text));
        if (r == 1) {
            Log("%s: smoke on Jin (%016llX %s) at %s: the Legends psys STARTED (%s; object %llX%s)", kName,
                static_cast<unsigned long long>(keys[i]), names[i], WhyName(why), text,
                static_cast<unsigned long long>(object), kept ? ", counted" : "");
            for (Held& h : g_held) {
                if (!h.object) {
                    h = Held{object, kept, now};
                    object = 0;
                    break;
                }
            }
            if (object) chihomura::PsysLetGo(object, kept);  // no room: let go now
            result = PsysResult::Started;
            break;
        }
        if (r == 2) result = PsysResult::Scanning;
        if (r == -1 && result == PsysResult::NotFound) result = PsysResult::NotReady;
        if (r == -2 && result == PsysResult::NotFound) result = PsysResult::Failed;
        if (i == 0) std::snprintf(where, sizeof(where), "%s", text);
    }
    const After next = AfterPsys(s.smoke, result, now - g_psysAskAt);
    if (next == After::Wait) return;
    g_psysAsk = Why::None;
    if (next == After::Done) return;
    if (next == After::Bomb) {
        g_bombAsk = why;
        g_bombAfter = PsysResultName(result);
        return;
    }
    Log("%s: smoke on Jin at %s: none of the %d Legends name(s) started (%s: %s): no smoke "
        "(spirit.txt `smoke psys`; `smoke auto` makes the game's smoke bomb then)",
        kName, WhyName(why), n, PsysResultName(result), where);
}

void Step(uintptr_t jin) {
    if (g_bombAsk == Why::None) return;
    const Why why = g_bombAsk;
    g_bombAsk = Why::None;
    const uintptr_t who = JinNow(jin);
    float place[3] = {};
    if (!who || !Read(who + kPlace, place, sizeof(place))) {
        Log("%s: smoke on Jin at %s: Jin's place not read: no smoke", kName, WhyName(why));
        return;
    }
    if (!smokeatpoint::Ready()) {
        Log("%s: smoke on Jin at %s: the game's smoke bomb spawn was not found: no smoke", kName,
            WhyName(why));
        return;
    }
    const uintptr_t made =
        smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, place, kBombLift, 0.0f, "spirit.txt's spawn smoke");
    Log("%s: smoke on Jin (the game's smoke bomb, ammo %d) at %s: %s at his feet (%.0f %.0f %.0f)%s%s", kName,
        smokeatpoint::kAmmoSmoke, WhyName(why), made ? "MADE" : "NOT made", place[0], place[1], place[2],
        g_bombAfter[0] ? "; the Legends psys: " : "", g_bombAfter);
}

bool KeepWeaponsAtDeath(const char* site) {
    if (!g_keep.load(std::memory_order_relaxed)) return false;
    Log("%s: hard: the weapons stay where they fell (%s: not given back)", kName, site ? site : "?");
    return true;
}

bool DeathIsFinal() { return g_final.load(std::memory_order_relaxed); }

void OnDeath(DeathListener listener) {
    if (!listener) return;
    for (auto& slot : g_listeners) {
        if (slot.load(std::memory_order_acquire) == listener) return;
    }
    for (auto& slot : g_listeners) {
        DeathListener empty = nullptr;
        if (slot.compare_exchange_strong(empty, listener, std::memory_order_acq_rel)) return;
    }
}

// The feature table's row (docs/FEATURE-BASE.md).
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "spirit"; }
    std::wstring_view Switch() const override { return L"spirit.txt"; }
    bool Install(const feature::InstallCtx& c) override {
        spirit::Install(c.base);
        return true;
    }
    void Remove() override {
        spirit::Remove();
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        spirit::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        spirit::NoteImage(c);
    }
    void OnBlend(const feature::BlendCtx&) override {
        spirit::GameTick();
    }
    void OnBody(const feature::BodyCtx& b) override {
        spirit::Step(b.jin);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::spirit
