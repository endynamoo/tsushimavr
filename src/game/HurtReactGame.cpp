#include "game/HurtReactGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/ChiHomuraGame.h"
#include "game/EnemyAIReactGame.h"
#include "game/KanashibariGame.h"
#include "game/KnockDown.h"

namespace tsv::hurtreact {
namespace {

// The hit record (KnockDown.h): flags +0x90, a Flinch's place +0xB0 and way +0xC0, a Stumble's way +0xD0.
constexpr uintptr_t kFlags = knockdown::kHitFlags;
constexpr uintptr_t kFlinchWhere = knockdown::kHitWhere;
constexpr uintptr_t kFlinchWay = 0xC0;
constexpr uintptr_t kStumbleWay = knockdown::kHitStumble;
// The person (EnemyReaction.h): life state, his melee component and its pair state.
constexpr uintptr_t kLifeState = 0x3DFC;  // 0 alive, 2 downed, 3 dead
constexpr uintptr_t kComp = 0x9C8;
constexpr uintptr_t kPairState = 0x10B0;  // -1: in no pair
constexpr uint64_t kDamageMs = 1000;       // the damage hook takes a watch this young

constexpr int kWatches = 4;
constexpr int kMostHeard = 6;

struct Heard {
    uint64_t cue = 0;
    int times = 0;
};

struct Watch {
    bool open = false;
    uintptr_t target = 0;
    uint32_t swing = 0;
    uint64_t openedMs = 0;
    Aim aim;
    float at[3] = {};
    bool thrust = false;
    float speed = 0.0f;
    float power = 0.0f;
    bool killed = false;
    bool staggerAsked = false;
    bool wayOn = true;
    Sound sound = Sound::Missing;
    float flinchBelow = 0.0f;
    // His damage function.
    bool damaged = false;
    bool wrote = false;
    Act act = Act::Leave;
    const char* why = "his damage function never showed the mod's hit";
    float was[2] = {NAN, NAN};
    // The sound.
    bool flesh = false;  // a flesh cue of the game's on him (before the mod's, or with `always`)
    uint64_t fleshCue = 0;
    bool fleshLate = false;  // one came after the mod's own played
    bool soundDone = false;
    bool modPlayed = false;  // the mod's own cue was made
    char played[200] = "";
    Heard heard[kMostHeard];
};

std::mutex g_lock;
Watch g_watch[kWatches];
std::atomic<int> g_open{0};
thread_local bool t_playing = false;  // the mod's own spawn is not the game's

bool Read(uintptr_t from, void* to, size_t size) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// HOOK-OUTPUT: the hit record handed to the damage hook, written before the hook returns.
bool PutHit(uintptr_t hit, uintptr_t offset, const void* bytes, size_t size) {
    if (hit < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(hit + offset), bytes, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void AddHeard(Watch& w, uint64_t cue) {
    for (Heard& h : w.heard) {
        if (h.cue == cue) {
            ++h.times;
            return;
        }
        if (!h.times) {
            h.cue = cue;
            h.times = 1;
            return;
        }
    }
}

const char* KnownName(uint64_t cue) {
    if (const char* n = FleshName(cue)) return n;
    static constexpr const char* kOthers[] = {kWetCue,
                                              "fx_blood_spray",
                                              "fx_blood_spray_med",
                                              "fx_blood_splatter_ground",
                                              "fx_hero_stagger_enemy",
                                              "wpn_hero_katana_impact",
                                              "wpn_hero_katana_impact_end",
                                              "wpn_hero_katana_whoosh_light",
                                              "wpn_hero_katana_whoosh_heavy",
                                              "wpn_hero_katana_block",
                                              "wpn_npc_katana_block",
                                              "mongol_melee"};
    for (const char* n : kOthers) {
        if (fxcat::NameHash(n) == cue) return n;
    }
    return nullptr;
}

void HeardText(const Watch& w, char* out, size_t size) {
    std::snprintf(out, size, "nothing");
    size_t used = 0;
    for (int i = 0; i < kMostHeard && w.heard[i].times && used + 1 < size; ++i) {
        const char* name = KnownName(w.heard[i].cue);
        char hex[20];
        std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(w.heard[i].cue));
        const int n = std::snprintf(out + used, size - used, "%s%s x%d", i ? ", " : "", name ? name : hex,
                                    w.heard[i].times);
        if (n < 0) break;
        used += static_cast<size_t>(n);
    }
}

// The watch's line. g_lock held.
void Line(const Watch& w, const char* end) {
    char reaction[300];
    if (w.act == Act::Leave) {
        std::snprintf(reaction, sizeof(reaction), "the game's own: NOT aimed (%s)", w.why);
    } else if (!w.wrote) {
        std::snprintf(reaction, sizeof(reaction), "%s: NOT aimed (the hit record could not be written)",
                      ActName(w.act));
    } else {
        std::snprintf(reaction, sizeof(reaction), "%s driven to his %s: AIMED (the game's way (%.2f %.2f) -> (%.2f %.2f))",
                      ActName(w.act), SideName(w.aim.toward), w.was[0], w.was[1], w.aim.way[0], w.aim.way[1]);
    }
    char heard[400];
    HeardText(w, heard, sizeof(heard));
    const char* flesh = w.fleshCue ? KnownName(w.fleshCue) : nullptr;
    char sound[300];
    if (w.sound == Sound::Off) {
        std::snprintf(sound, sizeof(sound), "none of the mod's (hurt_sound off)");
    } else if (*w.played) {
        std::snprintf(sound, sizeof(sound), "%s%s", w.played,
                      w.fleshLate ? "; the game's own came AFTER it (both heard)" : "");
    } else if (w.flesh) {
        std::snprintf(sound, sizeof(sound), "the game's own %s heard: none added", flesh ? flesh : "flesh cue");
    } else {
        std::snprintf(sound, sizeof(sound), "not played (%s)", w.soundDone ? "no Jin" : "the watch ended first");
    }
    Log("hit reaction: swing %u at %llX: from his %s (%.0f deg, %s) -> %s; sound: %s; heard on him: %s%s",
        w.swing, static_cast<unsigned long long>(w.target), SideName(w.aim.side), w.aim.deg, FromName(w.aim.from),
        reaction, sound, heard, end);
}

void Close(Watch& w, const char* end) {
    if (!w.open) return;
    Line(w, end);
    w.open = false;
    g_open.fetch_sub(1, std::memory_order_relaxed);
}

int PlayCue(uintptr_t jin, const char* name, const float at[3]) {
    t_playing = true;
    const int made = chihomura::SoundPlayOnce(jin, fxcat::NameHash(name), at);
    t_playing = false;
    return made;
}

const char* Made(int made) {
    return made == 1 ? "played" : made < 0 ? "NOT played (its audio code not found)" : "NOT played";
}

}  // namespace

void Open(uintptr_t target, uint32_t swing, const Blow& blow, bool thrust, float speed, float power,
          bool killed, bool staggerAsked) {
    if (!target) return;
    const enemyai::react::Settings s = enemyai::react::Now();
    if (!s.on) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    // His own watch, else a free one, else the oldest.
    Watch* into = nullptr;
    for (Watch& w : g_watch) {
        if (w.open && w.target == target) into = &w;
    }
    for (Watch& w : g_watch) {
        if (!into && !w.open) into = &w;
    }
    for (Watch& w : g_watch) {
        if (!into || (into->open && into->target != target && w.openedMs < into->openedMs)) into = &w;
    }
    if (into->open) Close(*into, into->target == target ? " (another blow on him came)" : " (a fifth blow came)");
    Watch w;
    w.open = true;
    w.target = target;
    w.swing = swing;
    w.openedMs = now;
    w.aim = AimOf(blow);
    std::memcpy(w.at, blow.at, sizeof(w.at));
    w.thrust = thrust;
    w.speed = speed;
    w.power = power;
    w.killed = killed;
    w.staggerAsked = staggerAsked;
    w.wayOn = s.hurtWay;
    w.sound = s.hurtSound == enemyai::react::kHurtSoundOff      ? Sound::Off
              : s.hurtSound == enemyai::react::kHurtSoundAlways ? Sound::Always
                                                                : Sound::Missing;
    w.flinchBelow = s.flinchBelow;
    *into = w;
    g_open.fetch_add(1, std::memory_order_relaxed);
}

void Drop(uintptr_t target) {
    std::lock_guard lock(g_lock);
    for (Watch& w : g_watch) {
        if (w.open && w.target == target) {
            w.open = false;
            g_open.fetch_sub(1, std::memory_order_relaxed);
        }
    }
}

void OnDamage(uintptr_t target, uintptr_t hit) {
    if (g_open.load(std::memory_order_relaxed) <= 0 || !target || !hit) return;
    uint32_t flags = 0;
    if (!Read(hit + kFlags, &flags, sizeof(flags)) || !(flags & knockdown::kModHitFlag)) return;
    HookIn in;
    Aim aim;
    float at[3] = {};
    {
        std::lock_guard lock(g_lock);
        const uint64_t now = GetTickCount64();
        Watch* found = nullptr;
        for (Watch& w : g_watch) {
            if (w.open && w.target == target && !w.damaged && now - w.openedMs <= kDamageMs) {
                found = &w;
                break;
            }
        }
        if (!found) return;
        found->damaged = true;
        in.wayOn = found->wayOn;
        in.aimKnown = found->aim.from != From::None;
        in.killed = found->killed;
        in.staggerAsked = found->staggerAsked;
        in.power = found->power;
        in.flinchBelow = found->flinchBelow;
        aim = found->aim;
        std::memcpy(at, found->at, sizeof(at));
    }
    in.flags = flags;
    int32_t life = 0;
    in.down = Read(target + kLifeState, &life, sizeof(life)) && life >= 2;
    in.bound = kanashibari::IsBound(target);
    uintptr_t comp = 0;
    int32_t pair = -1;
    in.inPair = Read(target + kComp, &comp, sizeof(comp)) && comp >= 0x10000 &&
                Read(comp + kPairState, &pair, sizeof(pair)) && pair != -1;
    const HookOut out = AtDamage(in);
    float was[4] = {NAN, NAN, 0.0f, 0.0f};
    bool wrote = false;
    const float way[4] = {aim.way[0], aim.way[1], 0.0f, 0.0f};
    if (out.act == Act::AimStumble) {
        Read(hit + kStumbleWay, was, sizeof(was));
        wrote = PutHit(hit, kStumbleWay, way, sizeof(way));
    } else if (out.act == Act::AimFlinch) {
        Read(hit + kFlinchWay, was, sizeof(was));
        wrote = PutHit(hit, kFlinchWay, way, sizeof(way));
    } else if (out.act == Act::ToFlinch) {
        Read(hit + kStumbleWay, was, sizeof(was));
        const float where[4] = {at[0], at[1], at[2], 1.0f};
        const uint32_t now = FlinchFlags(flags);
        wrote = PutHit(hit, kFlinchWhere, where, sizeof(where)) && PutHit(hit, kFlinchWay, way, sizeof(way)) &&
                PutHit(hit, kFlags, &now, sizeof(now));
    }
    std::lock_guard lock(g_lock);
    for (Watch& w : g_watch) {
        if (w.open && w.target == target && w.damaged) {
            w.act = out.act;
            w.why = out.why;
            w.wrote = wrote;
            w.was[0] = was[0];
            w.was[1] = was[1];
            break;
        }
    }
}

void NoteCue(uint64_t cue, uintptr_t owner, uintptr_t entity, uintptr_t place) {
    if (g_open.load(std::memory_order_relaxed) <= 0 || t_playing || cue == ~0ull) return;
    float at[3] = {};
    const bool placed = !entity && Read(place, at, sizeof(at)) && std::isfinite(at[0] + at[1] + at[2]);
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    for (Watch& w : g_watch) {
        if (!w.open || now - w.openedMs > kCloseMs || !AtBlow(w.target, owner, entity, placed, at, w.at)) continue;
        AddHeard(w, cue);
        if (FleshName(cue)) {
            if (!w.fleshCue) w.fleshCue = cue;
            if (w.modPlayed) {
                w.fleshLate = true;
            } else {
                w.flesh = true;
            }
        }
    }
}

void Tick(uintptr_t jin) {
    if (g_open.load(std::memory_order_relaxed) <= 0) return;
    struct Due {
        uintptr_t target = 0;
        uint32_t swing = 0;
        float at[3] = {};
        SoundPlan plan;
    };
    Due due[kWatches];
    int dues = 0;
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_lock);
        for (Watch& w : g_watch) {
            if (!w.open || w.soundDone) continue;
            if (now - w.openedMs < kWaitMs && !(w.flesh && w.sound != Sound::Always)) continue;
            w.soundDone = true;
            if (!ShouldPlay(w.sound, w.flesh) || !jin) continue;
            Due& d = due[dues++];
            d.target = w.target;
            d.swing = w.swing;
            std::memcpy(d.at, w.at, sizeof(d.at));
            d.plan = SoundFor(w.thrust, w.speed);
        }
    }
    for (int i = 0; i < dues; ++i) {
        const Due& d = due[i];
        const int made = PlayCue(jin, d.plan.cue, d.at);
        const int layer = d.plan.layer && made == 1 ? PlayCue(jin, d.plan.layer, d.at) : 0;
        char text[200];
        if (d.plan.layer && made == 1) {
            std::snprintf(text, sizeof(text), "the game's %s %s and %s %s (the mod's, at the contact)", d.plan.cue,
                          Made(made), d.plan.layer, Made(layer));
        } else {
            std::snprintf(text, sizeof(text), "the game's %s %s (the mod's, at the contact)", d.plan.cue, Made(made));
        }
        std::lock_guard lock(g_lock);
        for (Watch& w : g_watch) {
            if (w.open && w.target == d.target && w.swing == d.swing) {
                std::snprintf(w.played, sizeof(w.played), "%s", text);
                w.modPlayed = made == 1;
                break;
            }
        }
    }
    std::lock_guard lock(g_lock);
    for (Watch& w : g_watch) {
        if (w.open && now - w.openedMs >= kCloseMs) Close(w, "");
    }
}

}  // namespace tsv::hurtreact
