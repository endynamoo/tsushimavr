#include "game/KiGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#include "common/Log.h"
#include "game/HeapWatchGame.h"
#include "debug/DebugTools.h"
#include "game/CameraProbe.h"
#include "game/ChiHomuraGame.h"
#include "game/DefenseEvents.h"
#include "game/InfiniteResolveGame.h"
#include "game/IntroHorde.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"
#include "game/SpiritGame.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::ki {
namespace {

std::atomic<bool> g_on{true};          // ki.txt has no `off`
std::atomic<bool> g_gadgets{true};     // ki.txt has no `gadgets ammo`
std::atomic<bool> g_back{false};       // Jin came back (the respawn): the floor at the next tick
std::atomic<uint64_t> g_secondAt{0};   // a refusal's second short pulse is due then
std::atomic<bool> g_keyGained{false};  // a key completed (the readout's "+key")
std::atomic<bool> g_readoutUp{false};  // the readout had the strip at the last Tick (ReadoutUp)

std::mutex g_refuseLock;               // the newest refusal's text, for the readout
std::string g_refusal;
bool g_refusalNew = false;

constexpr float kCombatRadiusCm = 3000.0f;  // an aware enemy this near: in combat
constexpr uint64_t kCombatLookMs = 1000;

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnJinDeath(spirit::DeathEvent event, uintptr_t) {
    tsv::heapwatch::Event(event == spirit::DeathEvent::Downed ? "death: Jin downed"
          : event == spirit::DeathEvent::Died ? "death: Jin died"
          : event == spirit::DeathEvent::Back ? "death: Jin alive again (a reload)"
                                             : "death: Jin's life changed");
    if (event == spirit::DeathEvent::Back) g_back.store(true, std::memory_order_relaxed);
}

int MostKeys() { return static_cast<int>(The().Most() + 0.5f); }

}  // namespace

Pool& The() {
    static Pool pool;
    return pool;
}

bool On() { return g_on.load(std::memory_order_relaxed); }

bool ReadoutUp() { return g_readoutUp.load(std::memory_order_relaxed); }

bool Free() { return On() ? The().Free() : infiniteresolve::On(); }

bool GadgetsPay() { return On() && g_gadgets.load(std::memory_order_relaxed); }

const char* Unit() { return On() ? "Ki" : "Resolve"; }

float Cost(Ability a, float resolveCost) { return On() ? The().CostOf(a) : resolveCost; }

void MushinCosts(float* cost, float* drain, float* swing) {
    if (!On()) return;
    const Config c = The().config();
    if (cost) *cost = c.cost(Ability::Mushin).ki;
    if (drain) *drain = c.mushinDrain;
    if (swing) *swing = c.mushinSwing;
}

bool Read(uintptr_t base, float* have) {
    if (!On()) return base && mushin::ReadJinResolve(base, have);
    if (have) *have = The().Have();
    return true;
}

bool Pay(uintptr_t base, Ability a, float amount) {
    if (!On()) return base && mushin::SpendJinResolve(base, amount);
    Ask ask;
    const float before = The().Have();
    if (!The().Pay(a, GetTickCount64(), amount, &ask)) {
        char line[160];
        RefuseLine(AbilityName(a), ask, The().Most(), line, sizeof(line));
        Log("%s (at the spend)", line);
        return false;
    }
    const float after = The().Have();
    Log("%s: %s paid %g (%.2f -> %.2f, keys %d/%d)", kName, AbilityName(a),
        static_cast<double>(amount), before, after, KeysOf(after), MostKeys());
    return true;
}

bool Spend(uintptr_t base, Ability a, float amount) {
    if (!On()) return base && mushin::SpendJinResolve(base, amount);
    if (!(amount > 0.0f)) return true;
    const float before = The().Have();
    const float took = The().Drain(a, amount);
    const float after = The().Have();
    // The drain runs in small steps: a line when a key goes (or the last of it).
    if (KeysOf(after) != KeysOf(before) || (after <= 0.0f && before > 0.0f)) {
        Log("%s: %s drains (%.2f -> %.2f, keys %d/%d)", kName, AbilityName(a), before, after,
            KeysOf(after), MostKeys());
    }
    return took > 0.0f;
}

bool GrantSlot(float slots, const char* why) {
    if (!On()) {
        Log("%s: no extra slot for %s: ki.txt `off` (the game's Resolve pays)", kName, why ? why : "?");
        return false;
    }
    const float mostWas = The().Most() - The().ExtraMost();
    const float before = The().Have();
    The().SetExtraMost(slots);
    const float added = The().Fill();
    Log("%s: an EXTRA SLOT for %s: most %.0f -> %.0f, filled (%.2f -> %.2f, +%.2f)", kName, why ? why : "?",
        mostWas, The().Most(), before, The().Have(), added);
    return true;
}

void EndGrant(const char* why) {
    if (!(The().ExtraMost() > 0.0f)) return;
    const float mostWas = The().Most();
    const float before = The().Have();
    const float trimmed = The().SetExtraMost(0.0f);
    Log("%s: the extra slot taken back (%s): most %.0f -> %.0f, Ki %.2f -> %.2f (%.2f over it trimmed)", kName,
        why ? why : "?", mostWas, The().Most(), before, The().Have(), trimmed);
}

bool Granted() { return The().ExtraMost() > 0.0f; }

void SetGearSlots(int slots, const char* why) {
    const float want = slots > 0 ? static_cast<float>(slots) : 0.0f;
    if (The().GearMost() == want) return;
    const float mostWas = The().Most();
    const float before = The().Have();
    const float trimmed = The().SetGearMost(want);
    Log("%s: the gear's Ki slots +%.0f (%s): most %.0f -> %.0f, Ki %.2f -> %.2f (%.2f over it trimmed)%s", kName,
        The().GearMost(), why ? why : "?", mostWas, The().Most(), before, The().Have(), trimmed,
        On() ? "" : "; ki.txt off: the game's Resolve pays, so they wait for Ki");
}

void Refund(Ability a, const char* why) {
    if (!On()) return;
    const float back = The().Refund(a);
    if (back > 0.0f) {
        Log("%s: %s refunded %.2f (%s): %.2f now", kName, AbilityName(a), back, why ? why : "?",
            The().Have());
    }
}

void Refuse(const char* name, Refusal why, float have, float need, uint64_t leftMs) {
    Ask ask;
    ask.ok = false;
    ask.why = why;
    ask.have = have;
    ask.need = need;
    ask.leftMs = leftMs;
    const uint64_t now = GetTickCount64();
    if (why == Refusal::NotEnough) {
        xr::CuePulse(0.3f, 40);  // two short pulses, 80 ms apart (the second from Tick)
        g_secondAt.store(now + 80, std::memory_order_relaxed);
    } else if (why == Refusal::Cooldown) {
        xr::CuePulse(0.2f, 200);  // one long soft pulse
    } else {
        xr::TickPulse(0.2f);
    }
    char text[96];
    RefuseText(name, ask, text, sizeof(text));
    {
        std::lock_guard lock(g_refuseLock);
        g_refusal = text;
        g_refusalNew = true;
    }
    char line[192];
    RefuseLine(name, ask, On() ? The().Most() : 0.0f, line, sizeof(line));
    Log("%s%s", line, On() ? "" : " [ki.txt off: the game's Resolve]");
}

void Earn(Source s, const char* what) {
    if (!On()) return;
    const float before = The().Have();
    const float added = The().Earn(s);
    const float after = The().Have();
    if (KeysOf(after) > KeysOf(before)) g_keyGained.store(true, std::memory_order_relaxed);
    Log("%s: +%.2f for %s%s%s (%.2f -> %.2f, keys %d/%d)%s", kName, added, SourceName(s),
        what ? ": " : "", what ? what : "", before, after, KeysOf(after), MostKeys(),
        added <= 0.0f ? " (full)" : "");
}

float Fill(Source s, const char* what) {
    if (!On()) return 0.0f;
    const float before = The().Have();
    const float added = The().Fill();
    const float after = The().Have();
    if (KeysOf(after) > KeysOf(before)) g_keyGained.store(true, std::memory_order_relaxed);
    Log("%s: +%.2f for %s%s%s: FILLED (%.2f -> %.2f, keys %d/%d)", kName, added, SourceName(s),
        what ? ": " : "", what ? what : "", before, after, KeysOf(after), MostKeys());
    return added;
}

void Announce(const char* text) {
    if (!text || !*text) return;
    std::lock_guard lock(g_refuseLock);
    g_refusal = text;
    g_refusalNew = true;
}

void SetSettings(bool exists, const std::string& text) {
    static bool first = true;
    const Config c = Parse(exists ? text : std::string());
    The().Configure(c, first);
    first = false;
    g_on.store(c.on, std::memory_order_relaxed);
    g_gadgets.store(c.gadgets, std::memory_order_relaxed);
    std::string costs;
    for (int i = 0; i < kAbilities; ++i) {
        const Ability a = static_cast<Ability>(i);
        char one[64];
        const auto& k = c.cost(a);
        if (k.cooldownMs) {
            std::snprintf(one, sizeof(one), "%s%s %g (+%.0f s)", costs.empty() ? "" : ", ",
                          AbilityId(a), static_cast<double>(k.ki), k.cooldownMs / 1000.0);
        } else {
            std::snprintf(one, sizeof(one), "%s%s %g", costs.empty() ? "" : ", ", AbilityId(a),
                          static_cast<double>(k.ki));
        }
        costs += one;
    }
    std::string gains;
    for (int i = 0; i < kSources; ++i) {
        const Source s = static_cast<Source>(i);
        if (s == Source::Regen || s == Source::Ibuki) continue;
        char one[48];
        std::snprintf(one, sizeof(one), "%s%s %g", gains.empty() ? "" : ", ", SourceId(s),
                      static_cast<double>(c.gain(s)));
        gains += one;
    }
    if (!c.on) {
        Log("%s: ki.txt says off: the mod's abilities spend the game's Resolve again (the old "
            "path; infinite_resolve.txt makes them free)",
            kName);
    } else {
        Log("%s: %s: ON%s, %g keys at most, %g at the start, at least %g after a load or a "
            "respawn; out of combat (%.0f s calm) +%g Ki/s up to %g; costs in keys: %s; Mushin "
            "drains 1 key per %g s and %g per draw-cut; gains: %s (today: parries, dodges and "
            "kills)",
            kName, exists ? "ki.txt" : "no ki.txt (the defaults)", c.free ? ", FREE" : "",
            static_cast<double>(c.most), static_cast<double>(c.start), static_cast<double>(c.floor),
            c.calmMs / 1000.0, static_cast<double>(c.regen()), static_cast<double>(c.regenTo),
            costs.c_str(), static_cast<double>(c.mushinDrain), static_cast<double>(c.mushinSwing),
            gains.c_str());
        Log("%s: the koiguchi in combat (the thumb pushes the hilt up: the left grip on the scabbard "
            "and L3): %s",
            kName, c.koiguchiRegen > 0.0f ? "Ki fills faster while it is up (koiguchi_regen)" : "no boost (koiguchi_regen 0)");
        if (c.koiguchiRegen > 0.0f) {
            Log("%s: the koiguchi's boost: %.2f Ki/s (x%.1f the regen), up to the most, and %.1f s after "
                "it comes down", kName, static_cast<double>(c.regen() * c.koiguchiRegen),
                static_cast<double>(c.koiguchiRegen), kKoiguchiWindowMs / 1000.0);
        }
        Log("%s: infinite_resolve.txt no longer frees the mod's abilities while Ki is on (ki.txt "
            "`free` does; ki.txt `off` goes back to Resolve); the game's own Resolve (the heal, "
            "the revive) is the game's as before%s",
            kName, infiniteresolve::On() ? " (infinite_resolve.txt is on now)" : "");
    }
    if (c.badLines > 0) {
        Log("%s: %d line(s) of ki.txt not understood, the first: \"%s\"", kName, c.badLines,
            c.firstBad.c_str());
    }
}

void Tick(uintptr_t base, uint64_t now) {
    static bool listening = false;
    if (!listening) {
        listening = true;
        spirit::OnDeath(&OnJinDeath);
    }
    // The second short pulse of a "not enough" refusal (either mode).
    if (const uint64_t at = g_secondAt.load(std::memory_order_relaxed); at && now >= at) {
        g_secondAt.store(0, std::memory_order_relaxed);
        xr::CuePulse(0.3f, 40);
    }
    static uint64_t last = 0;
    const uint64_t dt = last && now > last ? (now - last > 200 ? 200 : now - last) : 0;
    last = now;
    static Readout readout;
    static uint32_t version = 0;
    if (!On()) {
        // The refusal's banner still shows (the old path's refusals go through Refuse too).
        std::string refusal;
        {
            std::lock_guard lock(g_refuseLock);
            if (g_refusalNew) refusal = g_refusal;
            g_refusalNew = false;
        }
        if (!refusal.empty()) {
            xr::debugpanellayer::UpdateBanner(refusal, kRefuseMs, kYawDeg, kPitchDeg);
        }
        g_readoutUp.store(false, std::memory_order_relaxed);
        return;
    }
    // The floor: a load (Jin's object changed) or the respawn (Spirit's Back).
    uintptr_t jin = 0;
    if (base) ReadValue(base + horde::kLocalHero, &jin);
    if (jin < 0x10000) jin = 0;
    static uintptr_t lastJin = 0;
    const bool back = g_back.exchange(false, std::memory_order_relaxed);
    if ((jin && jin != lastJin) || back) {
        const float added = The().Floor();
        Log("%s: %s: Ki %.2f (keys %d/%d)%s", kName, back ? "Jin is back (the respawn)" : "Jin found (a load)",
            The().Have(), The().Keys(), MostKeys(),
            added > 0.0f ? " (raised to the floor)" : "");
    }
    if (jin) lastJin = jin;
    // The defense bus: the parries and dodges (the mod's and the game's of one exchange once).
    {
        static defense::Cursor cursor = defense::Global().Subscribe(
            defense::Bit(defense::Kind::PerfectParry) | defense::Bit(defense::Kind::PerfectDodge) |
            defense::Bit(defense::Kind::Parry));
        static uint64_t lastAt[defense::kKinds] = {};
        defense::Event e;
        while (defense::Global().Next(cursor, &e)) {
            const int k = static_cast<int>(e.kind) % defense::kKinds;
            const uint64_t at = e.time ? e.time : now;
            if (lastAt[k] && at >= lastAt[k] && at - lastAt[k] < kSameEventMs) continue;
            lastAt[k] = at;
            const Source s = e.kind == defense::Kind::PerfectParry   ? Source::PerfectParry
                             : e.kind == defense::Kind::PerfectDodge ? Source::PerfectDodge
                                                                     : Source::Parry;
            Earn(s, defense::SourceName(e.source));
        }
    }
    // Out of combat: the regen (no aware enemy near for `calm`; not while Jin is down).
    {
        static Calm calm;
        static uint64_t looked = 0;
        static bool combat = false;
        if (now - looked >= kCombatLookMs) {
            looked = now;
            static debugtools::NearFoe listed[32];
            debugtools::FoeCount count;
            debugtools::AllFoesNear(listed, 32, kCombatRadiusCm, &count);
            combat = count.aware > 0;
        }
        const bool down = realhit::JinIsDead() || realhit::JinIsDowned();
        const Config c = The().config();
        // The koiguchi's boost (Ki.h KoiguchiBoost): in combat, the hilt pushed up by the thumb.
        {
            static KoiguchiBoost boost;
            static float gained = 0.0f;
            const BoostOut b = boost.Update(now, camera::KoiguchiUp(), combat && jin,
                                            down || c.free || !(c.koiguchiRegen > 0.0f));
            if (b.began) {
                gained = 0.0f;
                xr::OffHandTick(0.35f, 45);  // soft, the left hand
                Log("%s: the koiguchi in combat: Ki fills %.2f/s while the hilt is up and %.1f s after "
                    "(koiguchi_regen x%.1f of regen %.2f; %.2f now)",
                    kName, static_cast<double>(c.regen() * c.koiguchiRegen), kKoiguchiWindowMs / 1000.0,
                    static_cast<double>(c.koiguchiRegen), static_cast<double>(c.regen()),
                    static_cast<double>(The().Have()));
            }
            if (b.on && dt) {
                const float before = The().Have();
                gained += The().KoiguchiRegen(dt);
                const float after = The().Have();
                if (KeysOf(after) > KeysOf(before)) {
                    g_keyGained.store(true, std::memory_order_relaxed);
                    Log("%s: +1 key from the koiguchi in combat (%.2f, keys %d/%d)", kName, after,
                        KeysOf(after), MostKeys());
                }
            }
            if (b.ended) {
                Log("%s: the koiguchi's boost ends after %.1f s: +%.2f Ki (%s)", kName,
                    (now - boost.since()) / 1000.0, static_cast<double>(gained),
                    combat && !down ? "the hilt down" : "out of combat, Jin down or Ki free");
            }
        }
        if (calm.Update(now, combat || down || !jin, c.calmMs) && dt && !c.free) {
            const float before = The().Have();
            The().Regen(dt);
            const float after = The().Have();
            if (KeysOf(after) > KeysOf(before)) {
                g_keyGained.store(true, std::memory_order_relaxed);
                Log("%s: +1 key out of combat (%.2f, keys %d/%d)", kName, after, KeysOf(after),
                    MostKeys());
            }
        }
    }
    // The readout (Ki.h Readout): the keys while an ability runs, after a change, a refusal.
    ReadoutIn in;
    in.now = now;
    in.running = mushin::Active() || chihomura::Active();
    const uint32_t v = The().Version();
    in.changed = v != version;
    version = v;
    in.have = The().Have();
    in.most = The().Most();
    in.keyGained = g_keyGained.exchange(false, std::memory_order_relaxed);
    std::string refusal;
    {
        std::lock_guard lock(g_refuseLock);
        if (g_refusalNew) refusal = g_refusal;
        g_refusalNew = false;
    }
    if (!refusal.empty()) in.refusal = refusal.c_str();
    char text[96];
    const ReadoutOut out = readout.Update(in, text, sizeof(text));
    g_readoutUp.store(out.show, std::memory_order_relaxed);
    if (out.show && out.redraw) {
        xr::debugpanellayer::UpdateBanner(text, kBannerMs, kYawDeg, kPitchDeg);
    }
    if (out.began) Log("%s: the readout up: %s", kName, text);
}

}  // namespace tsv::ki
