#include "game/ArtFlightGame.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/ArtHelp.h"
#include "game/Broken.h"
#include "game/GroundRay.h"
#include "game/RealHit.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/TorsoGadgets.h"

namespace tsv::artflight {
namespace {

constexpr float kFlightMostS = 2.5f;   // the world's time a flight is followed
constexpr float kOwnReachCm = 45.0f;   // the mod's own passed this near his chest: a hit
constexpr int kMostInvisible = 4;      // invisible walls gone through on one line
constexpr int kMostChecks = 12;
constexpr uint64_t kCheckMs = 400;
constexpr int kMostAmmo = 31;

bool g_unlaunched[kMostAmmo] = {};  // made once, and not launched (its class): not used again

struct Check {
    uint64_t at = 0;  // when due, 0 none
    const char* name = "";
    bool own = false;
    uintptr_t who = 0;
    float before = 0.0f;
};
Check g_checks[kMostChecks];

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

float HealthOf(uintptr_t who) {
    float h = -1.0f;
    return who && ReadValue(who + broken::kHealth, &h) && std::isfinite(h) ? h : -1.0f;
}

void CheckLater(const Flight& f) {
    if (!f.who || f.before < 0.0f) return;
    for (Check& c : g_checks) {
        if (c.at) continue;
        c = Check{GetTickCount64() + kCheckMs, f.name, f.own, f.who, f.before};
        return;
    }
}

// The mod's own: moved along its arc this step, stopped by a wall, hitting its enemy.
Ended OwnStep(Flight* f, float dt, const float* chest) {
    Ended end;
    float v[3] = {}, next[3] = {}, wall[3] = {};
    kunai::Steer(f->arc, chest, f->t, dt, f->last, v);
    for (int k = 0; k < 3; ++k) next[k] = f->last[k] + v[k] * dt;
    const bool stopped = SolidBetween(f->last, next, wall);
    if (stopped) std::memcpy(next, wall, sizeof(next));
    if (chest) {
        const float apart = arthelp::SegmentNear(f->last, next, chest);
        if (apart < f->closest) f->closest = apart;
        if (apart <= kOwnReachCm) {
            realhit::SpellStrike strike;
            realhit::SpellHit(f->jin, realhit::RayIgnore(), f->who, f->strikes, f->name, &strike);
            if (!strike.made) {
                Log("%s: the mod's own hit on %llX was NOT made: %s", f->name, static_cast<unsigned long long>(f->who),
                    strike.why ? strike.why : "the game did not take it");
            }
            end.over = end.hit = true;
            end.why = strike.made ? "the mod's own hit, made" : "it reached its enemy, its hit NOT made";
        }
    }
    kunai::Unit(v, f->dir);
    std::memcpy(f->last, next, sizeof(next));
    ++f->steered;
    if (!end.over && stopped) {
        end.over = true;
        end.why = "it met something solid";
    }
    return end;
}

// The game's ammo: followed, and steered by its own setter.
Ended GameStep(Flight* f, float dt, const float* chest) {
    Ended end;
    uintptr_t vtable = 0;
    int32_t slot = -1;
    float at[3] = {}, v[3] = {};
    const bool alive = ReadValue(f->object, &vtable) && vtable == f->vtable &&
                       ReadValue(f->object + smokeatpoint::kListSlotAt, &slot) && slot != -1 &&
                       ReadValue(f->object + smokeatpoint::kPlaceAt, &at) && std::isfinite(at[0] + at[1] + at[2]);
    if (!alive) {
        end.over = true;
        end.why = "the game's ammo left its update list (it hit something)";
        return end;
    }
    std::memcpy(f->last, at, sizeof(at));
    ReadValue(f->object + smokeatpoint::kVelocityAt, &v);
    const float speed = kunai::Len(v);
    if (speed > 1.0f) kunai::Unit(v, f->dir);
    float d = -1.0f;
    if (chest) {
        d = kunai::Dist(at, chest);
        if (d < f->closest) f->closest = d;
    }
    if (d >= 0.0f && f->closest < 60.0f && d > f->closest + 150.0f) {
        end.over = true;
        end.why = "it passed through its enemy";
    } else if (f->t > 0.1f && speed < 50.0f) {
        end.over = true;
        end.why = "it stopped";
    } else if (f->arc.aimed && chest) {
        float want[3];
        kunai::Steer(f->arc, chest, f->t, dt, at, want);
        ++(smokeatpoint::SetVelocity(f->object, want) ? f->steered : f->refused);
    }
    return end;
}

}  // namespace

int Loaded(int ammo) {
    if (ammo >= 0 && ammo < kMostAmmo && g_unlaunched[ammo]) return 0;
    return smokeatpoint::TemplateLoaded(ammo);
}

bool SolidBetween(const float from[3], const float to[3], float at[3]) {
    const uintptr_t ignore = realhit::RayIgnore();
    if (!ignore) return false;
    float a[3] = {from[0], from[1], from[2]};
    float way[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    if (!kunai::Unit(way, way)) return false;
    for (int i = 0; i < kMostInvisible; ++i) {
        float hit[3] = {}, normal[3] = {};
        int surface = -1;
        groundray::Met met;
        if (!groundray::CastSolid(a, to, ignore, groundray::kSolidFlag, hit, normal, &surface, &met, true)) return false;
        if (met.flags < 0 || (met.flags & groundray::kGroundFlags) != 0) {
            if (at) std::memcpy(at, hit, sizeof(hit));
            return true;
        }
        // An invisible wall (GroundRay.h kGroundFlags): on from just past it.
        for (int k = 0; k < 3; ++k) a[k] = hit[k] + 2.0f * way[k];
        const float left[3] = {to[0] - a[0], to[1] - a[1], to[2] - a[2]};
        if (!(kunai::Dot(left, way) > 1.0f)) return false;
    }
    return false;
}

bool Launch(const Ask& ask, Flight* out) {
    Flight f;
    if (!ask.jin || !std::isfinite(ask.from[0] + ask.from[1] + ask.from[2]) || !kunai::Unit(ask.line, f.dir)) return false;
    float speed = ask.speed;
    f.own = true;
    f.ownWhy = "asked for (carrier own), or no fitting ammo of the game's loaded here";
    if (ask.ammo >= 0) {
        smokeatpoint::ThrowAsk t;
        t.ammo = ask.ammo;
        std::memcpy(t.place, ask.from, sizeof(t.place));
        std::memcpy(t.line, ask.line, sizeof(t.line));
        t.exactSpeed = t.least = ask.speed;
        t.groundZ = ask.groundZ;
        t.thrower = ask.jin;
        t.label = ask.name;
        const smokeatpoint::ThrowMade made = smokeatpoint::Throw(t);
        if (made.object && !*made.fail) {
            f.own = false;
            f.ownWhy = "";
            f.object = made.object;
            f.ammo = ask.ammo;
            speed = made.speed;
            ReadValue(made.object, &f.vtable);
        } else {
            f.ownWhy = made.fail;
            // Its template is there and the throw works, so it was this kind the launch does not take.
            if (ask.ammo < kMostAmmo && smokeatpoint::ThrowReady() && smokeatpoint::TemplateLoaded(ask.ammo) > 0) {
                g_unlaunched[ask.ammo] = true;
            }
        }
    }
    if (!kunai::MakeArc(ask.from, ask.line, ask.who ? ask.chest : nullptr, speed, ask.assist, &f.arc)) {
        if (f.own) return false;
        f.arc.aimed = false;  // the game's flies as it was launched
    }
    f.used = true;
    f.name = ask.name;
    f.jin = ask.jin;
    f.who = ask.who;
    f.strikes = ask.strikes;
    f.before = HealthOf(ask.who);
    std::memcpy(f.last, ask.from, sizeof(f.last));
    *out = f;
    return true;
}

Ended Step(Flight* f, float dt) {
    Ended end;
    if (!f->used || !(dt > 0.0f)) return end;
    float feet[3] = {};
    bool down = false;
    const bool enemy = f->who && debugtools::PersonNow(f->who, feet, &down);
    const float chest[3] = {feet[0], feet[1], feet[2] + kunai::kChestCm};
    end = f->own ? OwnStep(f, dt, enemy ? chest : nullptr) : GameStep(f, dt, enemy ? chest : nullptr);
    f->t += dt;
    if (!end.over && f->t > kFlightMostS) {
        end.over = true;
        end.why = "followed for its most time";
    }
    if (!end.over) return end;
    if (!f->own) end.hit = f->who && f->closest <= kunai::kHitCm;
    std::memcpy(end.place, f->last, sizeof(end.place));
    if (end.hit && enemy) {
        std::memcpy(end.place, chest, sizeof(end.place));
        std::memcpy(end.feet, feet, sizeof(end.feet));
        end.feetKnown = true;
    }
    if (end.hit) CheckLater(*f);
    f->used = false;
    return end;
}

void Tick(uintptr_t jin, uint64_t now) {
    for (Check& c : g_checks) {
        if (!c.at || now < c.at) continue;
        float feet[3] = {};
        bool down = false;
        const bool there = debugtools::PersonNow(c.who, feet, &down);
        const float health = there ? HealthOf(c.who) : -1.0f;
        Log("%s: %llX's health %.1f -> %.1f, 0.4 s after the %s hit%s", c.name, static_cast<unsigned long long>(c.who),
            c.before, health, c.own ? "mod's own" : "game's",
            !there ? ": he is gone" : down ? ": he is down" : health < c.before ? ": it counted" : ": NO damage");
        c = Check{};
    }
    // The ammo probe.
    static uint64_t since = 0, lastLook = 0;
    static int last[5] = {-2, -2, -2, -2, -2};
    if (!jin) {
        since = 0;
        return;
    }
    if (!since) since = now;
    if (now - since < 3000 || now - lastLook < 2000) return;
    lastLook = now;
    static constexpr int kKinds[5] = {1, 11, 30, 28, 18};
    char words[320] = "";
    bool changed = false;
    for (int i = 0; i < 5; ++i) {
        const int state = smokeatpoint::TemplateLoaded(kKinds[i]);
        changed = changed || state != last[i];
        last[i] = state;
        const size_t n = std::strlen(words);
        std::snprintf(words + n, sizeof(words) - n, "%s%s (%d) %s", i ? ", " : "", torsogadgets::AmmoName(kKinds[i]),
                      kKinds[i], state > 0 ? "loaded" : state == 0 ? "NOT loaded" : "not known");
    }
    if (changed) {
        Log("arts: the ammo probe: %s; the direct throw %s", words,
            smokeatpoint::ThrowReady() ? "ready" : "NOT ready (the mod's own fire and kunai fly)");
    }
}

}  // namespace tsv::artflight
