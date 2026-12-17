#include "game/ShieldSoundGame.h"

#include "game/WeaponTypes.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/ChiHomuraGame.h"
#include "game/JutsuSound.h"
#include "game/ShieldSound.h"

namespace tsv::shieldsound {
namespace {

constexpr int kMostHeard = 8;

struct Count {
    uint64_t cue = 0;
    const char* name = nullptr;
    int times = 0;
};

// One contact, and what came of it, for its line.
struct Now {
    Contact c;
    Shield shield = Shield::Round;
    int side = 0;
    const char* name = "a shield";
    const char* by = "";
    float at[3] = {};
    float speed = 0.0f;
    char played[200] = "";
    Count dropped[kMostHeard], heard[kMostHeard];
};

std::mutex g_lock;  // the settings and the contact; never held while the game is called
Settings g_settings;
Now g_now;
std::atomic<uint64_t> g_until{0};    // the contact's end (0: none): the doors' quick way out
thread_local bool t_playing = false;  // the mod's own spawn passes the door

bool Read(uintptr_t from, void* to, size_t size) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Add(Count* list, uint64_t cue, const char* name) {
    for (int i = 0; i < kMostHeard; ++i) {
        if (!list[i].times) {
            list[i] = {cue, name, 1};
            return;
        }
        if (list[i].cue == cue) {
            ++list[i].times;
            return;
        }
    }
}

void Text(const Count* list, char* out, size_t size) {
    std::snprintf(out, size, "none");
    size_t used = 0;
    for (int i = 0; i < kMostHeard && list[i].times && used + 1 < size; ++i) {
        char hex[20];
        std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(list[i].cue));
        const int n = std::snprintf(out + used, size - used, "%s%s x%d", i ? ", " : "",
                                    list[i].name ? list[i].name : hex, list[i].times);
        if (n < 0) break;
        used += static_cast<size_t>(n);
    }
}

// The contact is over: its line. g_lock held.
void Close(const char* why) {
    if (!g_now.c.open) return;
    g_now.c.open = false;
    g_until.store(0, std::memory_order_relaxed);
    char dropped[400], heard[500];
    Text(g_now.dropped, dropped, sizeof(dropped));
    Text(g_now.heard, heard, sizeof(heard));
    Log("shield sound: contact %u, %s: %s (the %s hand) %s %llX at %.0f cm/s%s%s: %s; the katana's dropped%s: %s; "
        "also heard there: %s%s",
        g_now.c.number, EventName(g_now.c.event), g_now.name, g_now.side == 0 ? "left" : "right",
        IsBash(g_now.c.event) ? "drove into" : "met the strike of", static_cast<unsigned long long>(g_now.c.foe),
        g_now.speed, *g_now.by ? ", met by " : "", g_now.by,
        g_now.c.played ? g_now.played : "nothing played (they never met)",
        g_settings.keepClash ? " (keep_clash: kept)" : "", dropped, heard, why);
}

// A new contact. g_lock held.
void Open(Event e, int side, const char* name, uintptr_t foe, const float at[3], float speed, const char* by,
          uint64_t ms) {
    Close("; another contact came");
    const uint32_t number = g_now.c.number;
    g_now = Now();
    g_now.c.number = number;
    g_now.c.Open(e, foe, GetTickCount64(), ms);
    g_now.shield = ShieldOf(name);
    g_now.side = side == 0 ? 0 : 1;
    g_now.name = name && name[0] ? name : "a shield";
    g_now.by = by;
    std::memcpy(g_now.at, at, sizeof(g_now.at));
    g_now.speed = std::isfinite(speed) ? speed : 0.0f;
    g_until.store(g_now.c.until, std::memory_order_relaxed);
}

// The contact's sound, when it is due, once. The game's thread; g_lock not held.
void PlayOwed(uintptr_t jin) {
    Settings s;
    Now n;
    {
        std::lock_guard lock(g_lock);
        if (!g_now.c.TakeOwed()) return;
        s = g_settings;
        n = g_now;
    }
    const uint64_t cue = CueFor(s, n.shield, n.c.event);
    int made = 0;
    if (s.source != Source::Synth && jin && std::isfinite(n.at[0] + n.at[1] + n.at[2])) {
        t_playing = true;
        made = chihomura::SoundPlayOnce(jin, cue, n.at);
        t_playing = false;
    }
    char game[112] = "", own[64] = "";
    if (s.source != Source::Synth) {
        const char* name = NameOf(cue);
        std::snprintf(game, sizeof(game), "the game's %s [%016llX] %s", name ? name : "cue",
                      static_cast<unsigned long long>(cue),
                      made == 1  ? "played"
                      : made < 0 ? "NOT played (its audio code not found)"
                                 : "NOT played");
    }
    if (s.source != Source::Game || made != 1) {
        const float volume = s.volume * Power(n.c.event, n.speed);
        const bool deep = n.c.event != Event::Block;
        const bool ok = jutsusound::Shield(deep, n.c.number, n.side, volume);
        std::snprintf(own, sizeof(own), "%sthe mod's own %s %s at %.2f", *game ? ", " : "", deep ? "bash" : "thud",
                      ok ? "played" : "NOT ready", volume);
    }
    std::lock_guard lock(g_lock);
    if (g_now.c.number == n.c.number) std::snprintf(g_now.played, sizeof(g_now.played), "%s%s", game, own);
}

// The player's blade on an enemy's shield: its own small queue, so it never ends a contact of the held
// shield's nor drops a sound.
constexpr uint64_t kStruckMs = 180;
constexpr int kMostStruck = 4;
struct StruckBlow {
    bool owed = false;
    Shield shield = Shield::Round;
    uintptr_t bearer = 0;
    uint64_t at = 0;
    float where[3] = {};
    float speed = 0.0f;
};
std::mutex g_struckLock;
StruckBlow g_struck[kMostStruck];
std::atomic<bool> g_struckOwed{false};

// The game's thread.
void PlayStruck(uintptr_t jin) {
    if (!g_struckOwed.exchange(false, std::memory_order_relaxed)) return;
    Settings s;
    {
        std::lock_guard lock(g_lock);
        s = g_settings;
    }
    StruckBlow due[kMostStruck];
    {
        std::lock_guard lock(g_struckLock);
        for (int i = 0; i < kMostStruck; ++i) {
            due[i] = g_struck[i];
            g_struck[i].owed = false;
        }
    }
    static uint32_t number = 0;
    for (const StruckBlow& b : due) {
        if (!b.owed || !s.on) continue;
        ++number;
        const uint64_t cue = CueFor(s, b.shield, Event::Block);
        int made = 0;
        if (s.source != Source::Synth && jin && std::isfinite(b.where[0] + b.where[1] + b.where[2])) {
            t_playing = true;
            made = chihomura::SoundPlayOnce(jin, cue, b.where);
            t_playing = false;
        }
        const float volume = s.volume * Power(Event::Block, b.speed);
        bool own = false;
        if (s.source != Source::Game || made != 1) own = jutsusound::Shield(false, 100000 + number, 1, volume);
        if (number <= 60) {
            const char* name = NameOf(cue);
            Log("shield sound: the player's blade on the shield of %llX at %.0f cm/s: the game's %s %s%s",
                static_cast<unsigned long long>(b.bearer), b.speed, name ? name : "cue",
                made == 1 ? "played" : "NOT played", own ? ", the mod's own thud too" : "");
        }
    }
}

}  // namespace

void Struck(int type, uintptr_t bearer, const float at[3], float speed) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_struckLock);
    StruckBlow* into = &g_struck[0];
    for (StruckBlow& b : g_struck) {
        if (b.bearer == bearer) {
            if (now - b.at < kStruckMs) return;
            into = &b;
            break;
        }
        if (b.at < into->at) into = &b;
    }
    into->owed = true;
    into->shield = type == 18 ? Shield::Tall : weapontypes::IsShield(type) && type != 17 ? Shield::Buckler : Shield::Round;
    into->bearer = bearer;
    into->at = now;
    std::memcpy(into->where, at, sizeof(into->where));
    into->speed = std::isfinite(speed) ? speed : 0.0f;
    g_struckOwed.store(true, std::memory_order_relaxed);
}

void SetFile(bool there, const std::string& text) {
    static bool said = false;
    const Settings s = Parse(there, text);
    {
        std::lock_guard lock(g_lock);
        if (said && s == g_settings) return;
        g_settings = s;
    }
    said = true;
    jutsusound::EnableShield(s.on);
    if (!s.on) {
        Log("shield sound: off (shield_sounds.txt %s): a held shield keeps the katana's sounds",
            there ? "says off" : "is not there");
        return;
    }
    Log("shield sound: ON: a strike that a held shield meets, and its bash, play %s shield impacts; the katana's are "
        "%s for %u ms (%d more cue(s) to drop); the mod's own at %.2f; %d word(s) not understood",
        SourceName(s.source), s.keepClash ? "KEPT (keep_clash)" : "dropped", s.windowMs, s.drops, s.volume, s.errors);
}

void GuardAsked(int side, const char* name, uintptr_t attacker, const float at[3], float speed, unsigned inMs) {
    std::lock_guard lock(g_lock);
    if (!g_settings.on) return;
    Open(Event::Counter, side, name, attacker, at, speed, "the game's guard",
         static_cast<uint64_t>(inMs > 1500 ? 1500 : inMs) + g_settings.windowMs);
}

void GuardMet(int side, const char* name, uintptr_t attacker, const float at[3], float speed, bool parry,
              const char* by) {
    std::lock_guard lock(g_lock);
    if (!g_settings.on) return;
    const Event e = parry ? Event::Counter : Event::Block;
    const uint64_t now = GetTickCount64();
    if (!g_now.c.Same(attacker, now)) {
        Open(e, side, name, attacker, at, speed, by, g_settings.windowMs);
    } else {
        // The strike its guard was asked for: it lands now, here.
        g_now.c.until = now + g_settings.windowMs;
        g_until.store(g_now.c.until, std::memory_order_relaxed);
        if (!g_now.c.played) {
            g_now.c.event = e;
            std::memcpy(g_now.at, at, sizeof(g_now.at));
        }
    }
    g_now.c.Owe();  // Tick plays it, in the next image's update
}

void BladeMet() {
    if (!g_until.load(std::memory_order_relaxed)) return;
    std::lock_guard lock(g_lock);
    if (!IsBash(g_now.c.event)) Close("; ended early: a blade met a strike");
}

void Bash(int side, const char* name, uintptr_t jin, uintptr_t target, const float at[3], float push, bool launch) {
    {
        std::lock_guard lock(g_lock);
        if (!g_settings.on) return;
        Open(launch ? Event::Launch : Event::Bump, side, name, target, at, push, "", g_settings.windowMs);
        g_now.c.Owe();
    }
    PlayOwed(jin);
}

void NoteHit(uintptr_t target) {
    if (!g_until.load(std::memory_order_relaxed)) return;
    std::lock_guard lock(g_lock);
    if (g_now.c.EndsAtHit(target, GetTickCount64())) Close("; ended early: another hit of the player's");
}

void Tick(uintptr_t jin) {
    PlayStruck(jin);
    if (!g_until.load(std::memory_order_relaxed)) return;
    PlayOwed(jin);
    std::lock_guard lock(g_lock);
    if (g_now.c.open && GetTickCount64() >= g_now.c.until) Close("");
}

bool DropCue(uint64_t cue, uintptr_t owner, uintptr_t entity, uintptr_t at) {
    const uint64_t until = g_until.load(std::memory_order_relaxed);
    if (!until || t_playing || GetTickCount64() >= until) return false;
    float place[3] = {};
    const bool placed = !entity && Read(at, place, sizeof(place)) && std::isfinite(place[0] + place[1] + place[2]);
    std::lock_guard lock(g_lock);
    if (!g_now.c.open) return false;
    bool atIt = g_now.c.foe && (owner == g_now.c.foe || entity == g_now.c.foe);
    if (!atIt && placed) {
        const float x = place[0] - g_now.at[0], y = place[1] - g_now.at[1], z = place[2] - g_now.at[2];
        atIt = x * x + y * y + z * z <= kReach * kReach;
    }
    if (Drops(g_settings, g_now.c.event, cue, atIt)) {
        Add(g_now.dropped, cue, NameOf(cue));
        if (Lands(SteelOf(cue))) g_now.c.Owe();  // the game's guard landed: the shield's sound is due
        return true;
    }
    const char* name = NameOf(cue);
    if (atIt || name) Add(g_now.heard, cue, name);
    return false;
}

bool DropPosted(uint32_t event) {
    const uint64_t until = g_until.load(std::memory_order_relaxed);
    if (!until || GetTickCount64() >= until) return false;
    std::lock_guard lock(g_lock);
    if (!g_now.c.open || !DropsEvent(g_settings, g_now.c.event, event)) return false;
    const Steel* steel = SteelOfEvent(event);
    Add(g_now.dropped, NameHash(steel->name), steel->name);
    if (Lands(steel)) g_now.c.Owe();
    return true;
}

}  // namespace tsv::shieldsound
