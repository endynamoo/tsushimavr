#include "game/SpiritGame.h"
#include "core/PerfHook.h"  // perf/game-thread
#include "game/PracticeYardGame.h"

#include <windows.h>

#include <algorithm>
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
#include "game/JinDown.h"
#include "game/JinState.h"
#include "game/NativeDrop.h"
#include "game/HurtReactGame.h"
#include "game/ShieldSoundGame.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/SpiritCreatorGame.h"
#include "game/SpiritFxGame.h"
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

// The sound (docs/SPIRIT-RESPAWN.md section 7): the game's audio spawn +0x5B4600(out, owner, tag,
// cue, entity, joint, pos) returns at once with nothing made when its cue is -1 (+0x5B4615: `cmp
// r9, -1`). The hook there turns the cue of an audio spawn OWNED by the spirit's own bomb (rdx)
// into -1: the bomb's impact (+0xBADBAE posts it with the bomb as the owner) and any other sound
// it owns, for kBombSoundWindowMs after it is made. A bomb the player throws is never the owner.
constexpr uintptr_t kAudioCheck = 0x5B4609;
constexpr uint8_t kAudioBytes[] = {0x33, 0xFF, 0x49, 0x8B, 0xE9, 0x89, 0x7C, 0x24, 0x68, 0x4C, 0x8B, 0xF1,
                                   0x49, 0x83, 0xF9, 0xFF, 0x75, 0x0F, 0x48, 0x89, 0x39, 0x48, 0x8B, 0xC1};
constexpr uintptr_t kAudioHook = 0x5B4615;
safetyhook::MidHook g_audioHook;
std::atomic<uint64_t> g_bomb{0};      // the spirit's last bomb (the ammo object)
std::atomic<uint64_t> g_bombAt{0};    // when it was made (ms)
std::atomic<int> g_soundWay{0};       // SoundWay, for the hook
std::atomic<uint32_t> g_bombDrops{0};
std::atomic<uint64_t> g_bombDropFirst{0};  // the first cue dropped (64-bit)
std::atomic<uint64_t> g_bombSaidAt{0};     // the bomb whose sound was summed up
// The first audio spawns of the window that were not the bomb's (the log: whose they were).
constexpr int kSeenMost = 6;
std::atomic<uint64_t> g_seenOwner[kSeenMost] = {}, g_seenCue[kSeenMost] = {};
std::atomic<int> g_seen{0};
uint64_t g_soundPlayed = 0;        // the cue played on Jin with the last bomb (the game's thread)
int g_soundResult = 0;             // SoundPlayOnce's answer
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
bool g_wakeDue = false;       // the spirit start's wake, not played yet (held by the samurai creator's moment)
bool g_wakeHeldSaid = false;  // its wait said in the log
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

// --- The down is the dying (JinDown.h, 2026-12-18) -----------------------------------------------
// [static, the pinned exe] The down's end, +0x8FB990(hero, out): [hero+0x3E00] (when he went down,
// the game's clock in 1/1440 s, +0x8E1EC0 adds the seconds) + 10 s with the revive offered, else
// 3.5 s (+0x13B1308); 0x7FFFFFFF when he is not downed. The downed update (+0xB86682) compares the
// clock with it, and once past it moves him on to his death by its own killing hit, submitted at
// +0xB86856 (`call +0x85AA40`, the hits' submit, mode 1). The hook takes the blows' cut off the end
// it gives: the game's own path to his death, only sooner. Nothing of his is written.
constexpr uint8_t kDownEndStart[16] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83,
                                       0xEC, 0x30, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0xFA};
constexpr uint32_t kDownEndBack = 0x24;      // the function's start, before kWindow's piece
constexpr uintptr_t kDownTime = 0x3E00;      // int: when he went down (the game's clock)
constexpr uintptr_t kDownKillCall = 0xB86856;  // the downed update's submit of his killing hit
constexpr uintptr_t kSubmit = 0x85AA40;        // the hits' submit (BlockHit.cpp kSubmit)
safetyhook::InlineHook g_downEndHook;
std::atomic<uintptr_t> g_downKillReturn{0};  // +0xB8685B once its call is checked, else 0
std::atomic<float> g_downBlow{1.5f};         // spirit.txt `down_blow`
std::atomic<float> g_downLength{0.0f};       // spirit.txt `down`: the down's length at most, s
std::atomic<int32_t> g_downStart{0};         // the down the cut is for (his +0x3E00)
std::atomic<int32_t> g_downCut{0};           // its cut, in the game's ticks
std::atomic<int32_t> g_downCutSaid{0};
std::mutex g_blowLock;
jindown::DownBlows g_blows;  // g_blowLock
uint64_t g_downAt = 0;       // the game's thread: GetTickCount64 at the down (NoteImage)

int32_t ClockNow() {
    int32_t clock = 0;
    return g_base && Read(g_base + nativedrop::kClockOffset, &clock, sizeof(clock)) ? clock : 0;
}

int32_t* OnDownEnd(uintptr_t hero, int32_t* out) {
    int32_t* end = g_downEndHook.call<int32_t*>(hero, out);
    if (!end || !g_final.load(std::memory_order_relaxed) || hero != g_jin.load(std::memory_order_relaxed)) {
        return end;
    }
    int32_t cut = g_downCut.load(std::memory_order_relaxed);
    int32_t start = 0;
    if (*end == jindown::kNever || !Read(hero + kDownTime, &start, sizeof(start))) return end;
    const int32_t was = *end;
    const float length = g_downLength.load(std::memory_order_relaxed);
    *end = jindown::EndByLength(was, start, length);
    if (*end != was) {
        static std::atomic<int32_t> said{0};
        if (said.exchange(start, std::memory_order_relaxed) != start) {
            Log("%s: death is final, so no lying downed: the down ends %.2f s after it began, not %.2f (spirit.txt "
                "`down %.1f`); the game moves the samurai on to death itself",
                kName, static_cast<double>(*end - start) / jindown::kTicksPerSecond,
                static_cast<double>(was - start) / jindown::kTicksPerSecond, length);
        }
    }
    if (cut <= 0 || start != g_downStart.load(std::memory_order_relaxed)) return end;
    *end = std::min(*end, jindown::EndAfterCut(was, cut));
    if (was != jindown::kNever && g_downCutSaid.exchange(cut, std::memory_order_relaxed) != cut) {
        Log("%s: the down's end asked: %.2f s after the down, not %.2f (cut %.2f s): %.2f s left by the game's "
            "clock; past it the game moves the samurai on to death itself",
            kName, static_cast<double>(*end - start) / jindown::kTicksPerSecond,
            static_cast<double>(was - start) / jindown::kTicksPerSecond,
            static_cast<double>(cut) / jindown::kTicksPerSecond,
            static_cast<double>(*end - ClockNow()) / jindown::kTicksPerSecond);
    }
    return end;
}

void InstallDownEnd(uintptr_t base) {
    const uintptr_t fn = base + g_found[kWindow].at - kDownEndBack;
    const bool startOk = std::memcmp(reinterpret_cast<const void*>(fn), kDownEndStart, sizeof(kDownEndStart)) == 0;
    if (startOk) {
        g_downEndHook = safetyhook::create_inline(reinterpret_cast<void*>(fn), reinterpret_cast<void*>(&OnDownEnd));
    }
    // The downed update's submit of his killing hit: `E8 rel32` to the hits' submit.
    uint8_t call[5] = {};
    const bool read = Read(base + kDownKillCall, call, sizeof(call));
    int32_t rel = 0;
    std::memcpy(&rel, call + 1, sizeof(rel));
    const bool callOk = read && call[0] == 0xE8 &&
                        base + kDownKillCall + sizeof(call) + static_cast<int64_t>(rel) == base + kSubmit;
    g_downKillReturn.store(callOk ? base + kDownKillCall + sizeof(call) : 0, std::memory_order_relaxed);
    Log("%s: the down's end +0x%llX %s; its killing hit's submit +0x%llX %s: %s", kName,
        static_cast<unsigned long long>(fn - base),
        !startOk ? "NOT as expected (not hooked)" : g_downEndHook ? "hooked" : "the hook FAILED",
        static_cast<unsigned long long>(kDownKillCall), callOk ? "found" : "NOT as expected",
        callOk ? "with final death, a blow on the downed samurai is dropped (no reaction) and cuts the down "
                 "(spirit.txt down_blow)"
               : "the blows on the downed samurai go to the game as before");
}

void OnAudioSpawn(SafetyHookContext& ctx) {
    // A silent signal bomb's own sounds (SmokeAtPointGame.h Muted: fortress_react's and raids'
    // far signal columns), whatever spirit.txt says.
    if (ctx.r9 != ~0ull && smokeatpoint::Muted(ctx.rdx)) {
        ctx.r9 = ~0ull;
        return;
    }
    // The katana's clash on a strike the held shield met (ShieldSoundGame.h). Here, past the three
    // pushes and the frame (0x48), the caller's stack arguments are the entity (+0x70) and the
    // place (+0x80).
    if (ctx.r9 != ~0ull) {
        uintptr_t entity = 0, place = 0;
        const bool read =
            Read(ctx.rsp + 0x70, &entity, sizeof(entity)) && Read(ctx.rsp + 0x80, &place, sizeof(place));
        if (read && shieldsound::DropCue(ctx.r9, ctx.rdx, entity, place)) {
            ctx.r9 = ~0ull;
            return;
        }
        // A real hit's sound (HurtReactGame.h): the game's own flesh cue heard on him is not doubled.
        if (read) hurtreact::NoteCue(ctx.r9, ctx.rdx, entity, place);
    }
    const uint64_t bomb = g_bomb.load(std::memory_order_relaxed);
    if (!bomb) return;
    const uint64_t since = GetTickCount64() - g_bombAt.load(std::memory_order_relaxed);
    if (since > kBombSoundWindowMs) return;
    const SoundWay way = static_cast<SoundWay>(g_soundWay.load(std::memory_order_relaxed));
    if (DropAudio(ctx.rdx, bomb, since, way)) {
        uint64_t none = 0;
        g_bombDropFirst.compare_exchange_strong(none, ctx.r9, std::memory_order_relaxed);
        g_bombDrops.fetch_add(1, std::memory_order_relaxed);
        ctx.r9 = ~0ull;  // the game's own "no cue": returns with nothing made
        return;
    }
    if (since <= 500) {
        const int i = g_seen.fetch_add(1, std::memory_order_relaxed);
        if (i < kSeenMost) {
            g_seenOwner[i].store(ctx.rdx, std::memory_order_relaxed);
            g_seenCue[i].store(ctx.r9, std::memory_order_relaxed);
        }
    }
}

void InstallAudio(uintptr_t base) {
    uint8_t bytes[sizeof(kAudioBytes)] = {};
    const bool same = Read(base + kAudioCheck, bytes, sizeof(bytes)) &&
                      std::memcmp(bytes, kAudioBytes, sizeof(kAudioBytes)) == 0;
    if (same) g_audioHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kAudioHook), TSV_PERF_MID(OnAudioSpawn, "SpiritGame: OnAudioSpawn"));
    Log("%s: the game's audio spawn +0x5B4600 %s", kName,
        !same         ? "NOT found (other bytes at +0x5B4609): the spirit's smoke bomb and the far signal columns keep their own sounds"
        : g_audioHook ? "hooked at +0x5B4615: the spirit's own smoke bomb's sounds can be dropped (`sound`), and the far signal columns' always are"
                      : "found, but the hook FAILED: the bomb keeps its own sound");
}

// After the window: what the spirit's bomb sounded like (the game's thread).
void SaySound(uint64_t now) {
    const uint64_t bomb = g_bomb.load(std::memory_order_relaxed);
    if (!bomb || g_bombSaidAt.load(std::memory_order_relaxed) == bomb) return;
    if (now - g_bombAt.load(std::memory_order_relaxed) <= kBombSoundWindowMs) return;
    g_bombSaidAt.store(bomb, std::memory_order_relaxed);
    const SoundWay way = static_cast<SoundWay>(g_soundWay.load(std::memory_order_relaxed));
    const uint32_t drops = g_bombDrops.load(std::memory_order_relaxed);
    char played[160] = "nothing played";
    if (PlaysLegendsSound(way)) {
        std::snprintf(played, sizeof(played), "Legends spawn-in %016llX (%s) %s on Jin",
                      static_cast<unsigned long long>(g_soundPlayed),
                      g_soundPlayed == fxcat::NameHash(kSpawnSoundName) ? kSpawnSoundName : "spirit.txt's sound_event",
                      g_soundResult == 1    ? "played"
                      : g_soundResult == -1 ? "NOT played (the game's audio code not found)"
                                            : "NOT played (the game made nothing: an unknown cue?)");
    }
    if (!DropsBombSound(way)) {
        Log("%s: sound: the smoke bomb's own sound kept (`sound bomb`)", kName);
        return;
    }
    if (drops) {
        Log("%s: sound: the bomb's %016llX dropped (%u of its sound(s)), %s", kName,
            static_cast<unsigned long long>(g_bombDropFirst.load(std::memory_order_relaxed)), drops, played);
        return;
    }
    char seen[400] = "";
    const int n = g_seen.load(std::memory_order_relaxed);
    for (int i = 0; i < n && i < kSeenMost; ++i) {
        char one[64];
        std::snprintf(one, sizeof(one), "%s%016llX by %llX", i ? ", " : "",
                      static_cast<unsigned long long>(g_seenCue[i].load(std::memory_order_relaxed)),
                      static_cast<unsigned long long>(g_seenOwner[i].load(std::memory_order_relaxed)));
        std::strncat(seen, one, sizeof(seen) - std::strlen(seen) - 1);
    }
    Log("%s: sound: NO audio spawn owned by the bomb %llX in %llu ms (%s; the first others: %s): its "
        "sound went another way, %s",
        kName, static_cast<unsigned long long>(bomb), static_cast<unsigned long long>(kBombSoundWindowMs),
        g_audioHook ? "the hook was in" : "no hook", n ? seen : "none", played);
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
    InstallAudio(base);
    fxgame::Install(base);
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
    InstallDownEnd(base);
    Log("%s: the revive's cost +0x%X and both offers (the down's end +0x%X, the revive self +0x%X) "
        "found: %s",
        kName, g_found[kCost].at, g_found[kWindow].at, g_found[kSelfRevive].at,
        g_costHook ? "hooked (with final_death, the revive is never offered after the spirit start)"
                   : "the hook FAILED: the game's revive stands");
}

void Remove() {
    g_final.store(false, std::memory_order_relaxed);
    g_keep.store(false, std::memory_order_relaxed);
    g_costHook = {};
    g_downEndHook = {};
    g_downKillReturn.store(0, std::memory_order_relaxed);
    g_audioHook = {};
    fxgame::Remove();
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
    g_soundWay.store(static_cast<int>(s.sound), std::memory_order_relaxed);
    g_downBlow.store(s.downBlow, std::memory_order_relaxed);
    g_downLength.store(s.down, std::memory_order_relaxed);
    if (!s.on) {
        g_final.store(false, std::memory_order_relaxed);
        g_keep.store(false, std::memory_order_relaxed);
    }
    if (changed && (s.on || present)) {
        Log("%s: spirit.txt %s: spawn_fx %s%s%s at every spawn after the spirit start%s; final death "
            "%s%s; hard %s (the weapons dropped at a death %s); the effect %d ms after play settles%s%s",
            kName, s.on ? "ON" : "off", fx::SpawnFxName(SpawnFxOfSmoke(s.smoke)), s.key ? " (effect " : "",
            s.key ? s.keyName.c_str() : "", s.key ? " first)" : "",
            s.finalDeath ? "ON" : "off",
            s.finalDeath && !g_hooked.load(std::memory_order_relaxed) ? " (but the revive's code was not hooked)" : "",
            s.hard ? "ON" : "off", s.hard ? "stay where they fell" : "are given back",
            s.delayMs, s.wake ? "; the wake on the shore too" : "", s.anytime ? "; ANYTIME: no gate (tests)" : "");
        Log("%s: spirit.txt: down_blow %.1f s (with final death, each blow on the downed samurai is dropped, "
            "no reaction, and %s)",
            kName, s.downBlow,
            s.downBlow >= kMostDownBlow ? "the first one ends the down"
            : s.downBlow > 0.0f         ? "cuts that much off the down's end"
                                        : "leaves the down's length alone");
        Log("%s: spirit.txt: sound %s (%s; the cue %016llX%s%s)", kName, SoundWayName(s.sound),
            s.sound == SoundWay::Legends ? "the spirit's smoke bomb's own sound dropped, the Legends spawn-in played on Jin"
            : s.sound == SoundWay::Off   ? "the spirit's smoke bomb's own sound dropped, nothing played"
                                         : "the smoke bomb's own sound",
            static_cast<unsigned long long>(SpawnSound(s)), s.soundEvent ? ", sound_event " : "",
            s.soundEvent ? s.soundEventName.c_str() : "");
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
    SaySound(now);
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
    // The training yard (PracticeYardGame.h): no final death while it runs (its lethal guard keeps
    // you at 1 health too; this is the second lock).
    const bool yard = practiceyard::Running();
    static bool yardSaid = false;
    if (yard != yardSaid) {
        yardSaid = yard;
        if (open && s.finalDeath) {
            Log("%s: %s", kName, yard ? "the training yard runs: death is NOT final while it does"
                                      : "the training yard ended: death is final again");
        }
    }
    g_final.store(open && s.finalDeath && !yard && g_hooked.load(std::memory_order_relaxed),
                  std::memory_order_relaxed);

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
                g_downAt = now;
                Log("%s: Jin is DOWN%s%s", kName,
                    final ? ": death is final (the game's revive will not be offered; the down ends "
                            "in about 3.5 s); the down is the dying: the hands let go now"
                          : open ? " (final_death off: the game's revive stands)"
                                 : " (the gate is closed: the game's revive stands)",
                    final && g_downKillReturn.load(std::memory_order_relaxed)
                        ? ", and each blow on the samurai in it is dropped (no reaction) and brings the death closer"
                        : "");
                break;
            case DeathEvent::Died: {
                int32_t start = 0;
                const bool startRead = jin && Read(jin + kDownTime, &start, sizeof(start));
                int blows = 0;
                {
                    std::lock_guard lock(g_blowLock);
                    blows = startRead ? g_blows.Count(start) : 0;
                }
                char down[160] = "";
                if (g_downAt && now >= g_downAt && now - g_downAt <= 120000) {
                    std::snprintf(down, sizeof(down), "; %.2f s after the down, %d blow(s) in it (the down cut %.2f s)",
                                  static_cast<double>(now - g_downAt) / 1000.0, blows,
                                  static_cast<double>(jindown::CutTicks(blows, g_downBlow.load(std::memory_order_relaxed))) /
                                      jindown::kTicksPerSecond);
                }
                g_downAt = 0;
                Log("%s: Jin DIED%s%s%s", kName, final ? ": no getting back up" : "",
                    s.hard && open ? "; hard: the weapons he dropped stay where they fell" : "", down);
                break;
            }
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
    // At most once every 2 s while he is down (it was asked about every 8 ms: one line each).
    static uint64_t refusedLogTick = 0;
    const uint64_t refusedNow = GetTickCount64();
    if (refused != g_refusedSaid && lifeNow != Life::Alive &&
        (refusedLogTick == 0 || refusedNow - refusedLogTick >= 2000)) {
        refusedLogTick = refusedNow;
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
    // The wake waits while the spirit start's "Create your samurai" moment holds it (spirit_creator.txt,
    // SpiritCreatorGame.h): the onryō rises once the samurai is made.
    if (s.wake && spiritDone && !g_wasSpiritDone) {
        g_wakeDue = true;
        g_wakeHeldSaid = false;
    }
    if (!spiritDone) g_wakeDue = false;
    const bool wakeHeld = g_wakeDue && spiritcreator::HoldsWake();
    if (wakeHeld && !g_wakeHeldSaid) {
        g_wakeHeldSaid = true;
        Log("%s: the wake on the shore waits for the samurai creator's Rise (spirit_creator.txt)", kName);
    }
    in.wake = g_wakeDue && !wakeHeld;
    if (in.wake) {
        if (g_wakeHeldSaid) Log("%s: the wake on the shore let go (the samurai creator's moment ended)", kName);
        g_wakeDue = false;
    }
    in.delayMs = s.delayMs;
    g_wasSpiritDone = spiritDone;
    const Why why = g_spawns.Update(in);
    if (g_spawns.TakeDropped()) {
        Log("%s: a spawn waited %llu s for play to settle and was dropped (no smoke)", kName,
            static_cast<unsigned long long>(kMostPendingMs / 1000));
    }
    if (why == Why::None) return;
    if (why == Why::Death || why == Why::Load) g_memory.Spawned(now);
    // The Legends spawn-in's memory scan (SpiritFx.h stage 2) started at the first spawn, gate or
    // not, so its finds are there by the first respawn.
    if (s.smoke == SmokeWay::Auto || s.smoke == SmokeWay::Psys || s.smoke == SmokeWay::Probe) {
        fxgame::Prepare("a spawn (spawn_fx legends, legends_only or probe)");
    }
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
    // `spawn_fx probe`: the Legends spawn-in looked for and logged, the smoke bomb shown.
    if (s.smoke == SmokeWay::Probe) {
        char probeWhy[256] = "";
        const int r = jin ? fxgame::FindSpawnIn(jin, probeWhy, sizeof(probeWhy)) : 0;
        Log("%s: spawn_fx probe on Jin at %s: the Legends spawn-in %s (%s); not started (probe): the smoke bomb",
            kName, WhyName(why), r == 1 ? "FOUND, playable" : r == -1 ? "code not found" : "not playable",
            jin ? probeWhy : "no Jin");
        g_psysAsk = Why::None;
        g_bombAsk = why;
        g_bombAfter = "spirit.txt `spawn_fx probe`";
        return;
    }
    // The Legends spawn-in: the hero script's own `fxp_spawn` (SpiritFxGame.h; section 8).
    char heroWhy[256] = "";
    {
        uintptr_t object = 0;
        bool kept = false;
        const int r = jin ? fxgame::PlaySpawnIn(jin, &object, &kept, heroWhy, sizeof(heroWhy)) : 0;
        if (r == 1) {
            Log("%s: spawn_fx on Jin at %s: the Legends spawn-in STARTED (%s; object %llX%s)", kName, WhyName(why),
                heroWhy, static_cast<unsigned long long>(object), kept ? ", counted" : "");
            for (Held& h : g_held) {
                if (!h.object) {
                    h = Held{object, kept, now};
                    object = 0;
                    break;
                }
            }
            if (object) chihomura::PsysLetGo(object, kept);
            if (PlaysLegendsSound(s.sound)) {
                float place[3] = {};
                const int played = Read(jin + kPlace, place, sizeof(place))
                                       ? chihomura::SoundPlayOnce(jin, SpawnSound(s), place) : 0;
                Log("%s: sound: Legends spawn-in %016llX %s on Jin (with the effect)", kName,
                    static_cast<unsigned long long>(SpawnSound(s)), played == 1 ? "played" : "NOT played");
            }
            g_psysAsk = Why::None;
            return;
        }
        if (r == -1) result = PsysResult::NotReady;
    }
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
            if (PlaysLegendsSound(s.sound)) {
                float place[3] = {};
                const int played = Read(jin + kPlace, place, sizeof(place))
                                       ? chihomura::SoundPlayOnce(jin, SpawnSound(s), place) : 0;
                Log("%s: sound: Legends spawn-in %016llX %s on Jin (with the psys)", kName,
                    static_cast<unsigned long long>(SpawnSound(s)), played == 1 ? "played" : "NOT played");
            }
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
        static char after[400];
        std::snprintf(after, sizeof(after), "not started (%s)%s%s", heroWhy, n ? "; the effect key: " : "",
                      n ? PsysResultName(result) : "");
        g_bombAfter = after;
        return;
    }
    Log("%s: spawn_fx on Jin at %s: the Legends spawn-in not started (%s)%s%s%s: nothing shown "
        "(spirit.txt `spawn_fx legends_only`; `spawn_fx legends` makes the game's smoke bomb then)",
        kName, WhyName(why), heroWhy, n ? "; the effect key: " : "", n ? PsysResultName(result) : "",
        n ? where : "");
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
    const Settings s = Current();
    // The window opens before the spawn: its own sounds may come in the same call.
    g_bombDrops.store(0, std::memory_order_relaxed);
    g_bombDropFirst.store(0, std::memory_order_relaxed);
    g_seen.store(0, std::memory_order_relaxed);
    g_bombAt.store(GetTickCount64(), std::memory_order_relaxed);
    g_bomb.store(0, std::memory_order_relaxed);
    const uintptr_t made =
        smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, place, kBombLift, 0.0f, "spirit.txt's spawn smoke");
    g_bombAt.store(GetTickCount64(), std::memory_order_relaxed);
    g_bomb.store(made, std::memory_order_relaxed);
    g_soundPlayed = 0;
    g_soundResult = 0;
    if (made && PlaysLegendsSound(s.sound)) {
        g_soundPlayed = SpawnSound(s);
        g_soundResult = chihomura::SoundPlayOnce(who, g_soundPlayed, place);
    }
    Log("%s: smoke on Jin (the game's smoke bomb, ammo %d) at %s: %s at his feet (%.0f %.0f %.0f)%s%s", kName,
        smokeatpoint::kAmmoSmoke, WhyName(why), made ? "MADE" : "NOT made", place[0], place[1], place[2],
        g_bombAfter[0] ? "; the Legends spawn-in: " : "", g_bombAfter);
}

bool KeepWeaponsAtDeath(const char* site) {
    if (!g_keep.load(std::memory_order_relaxed)) return false;
    Log("%s: hard: the weapons stay where they fell (%s: not given back)", kName, site ? site : "?");
    return true;
}

bool DeathIsFinal() { return g_final.load(std::memory_order_relaxed); }

uintptr_t DownKillReturn() { return g_downKillReturn.load(std::memory_order_relaxed); }

jindown::DownHit OnDownHit(uintptr_t striker, uint32_t id, bool fromDownEnd, int32_t pairState) {
    bool healthRead = false, lifeRead = false;
    float health = 0.0f;
    int32_t life = -1;
    realhit::JinState(&healthRead, &health, &lifeRead, &life);
    const bool downed = LifeOf(lifeRead, life, healthRead, health) == Life::Downed;
    // Without the killing hit's submit checked, nothing is dropped: it could be his death's.
    const bool final = g_final.load(std::memory_order_relaxed) && g_downKillReturn.load(std::memory_order_relaxed);
    const jindown::DownHit h = jindown::OnDownHit(downed, final, fromDownEnd, striker != 0, pairState);
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    int32_t start = 0;
    if (h == jindown::DownHit::Pass || !jin || !Read(jin + kDownTime, &start, sizeof(start))) {
        return h;
    }
    const uint64_t now = GetTickCount64();
    static int32_t saidStart = 0;
    static uint32_t saidId = 0;
    static uintptr_t saidStriker = 0;
    if (h == jindown::DownHit::Game) {
        if (saidStart != start || saidStriker != 0) {
            saidStart = start;
            saidStriker = 0;
            int blows = 0;
            {
                std::lock_guard lock(g_blowLock);
                blows = g_blows.Count(start);
            }
            Log("%s: the down is over: the game's own killing hit on the samurai goes through (%d blow(s) in the "
                "down, %.2f s since it began by the game's clock)",
                kName, blows, static_cast<double>(ClockNow() - start) / jindown::kTicksPerSecond);
        }
        return h;
    }
    if (h == jindown::DownHit::Pair) {
        if (saidStart != start || saidStriker != striker || saidId != id) {
            saidStart = start;
            saidStriker = striker;
            saidId = id;
            Log("%s: a hit on the downed samurai by %llX (attack %u) while a pair has the samurai (pair state %d): "
                "goes to the game (its own kill move)",
                kName, static_cast<unsigned long long>(striker), id, pairState);
        }
        return h;
    }
    bool fresh = false;
    int blows = 0;
    {
        std::lock_guard lock(g_blowLock);
        fresh = g_blows.Blow(start, striker, id, now);
        blows = g_blows.Count(start);
    }
    if (fresh) {
        const float per = g_downBlow.load(std::memory_order_relaxed);
        const int32_t cut = jindown::CutTicks(blows, per);
        if (blows == 1) g_downCutSaid.store(0, std::memory_order_relaxed);  // a new down's first
        g_downStart.store(start, std::memory_order_relaxed);
        g_downCut.store(cut, std::memory_order_relaxed);
        Log("%s: blow %d on the downed samurai by %llX (attack %u), %.2f s into the down: DROPPED at the submit "
            "(no damage, no reaction: the down is not started again); the down cut %.2f s in all (down_blow %.1f)",
            kName, blows, static_cast<unsigned long long>(striker), id,
            static_cast<double>(ClockNow() - start) / jindown::kTicksPerSecond,
            static_cast<double>(cut) / jindown::kTicksPerSecond, per);
    }
    return h;
}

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
