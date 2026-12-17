#pragma once

#include <cstdint>

#include "game/KunaiArc.h"

// A thing an onryō's art sends at an enemy (Onibi's fire, Tsukumo's spirit kunai), in the game: on
// the game's own ammo where one fits and is loaded (its own hit, burn and stagger), else the mod's
// own (`own`: the art draws it, it is moved here, stops at walls, and hits by the mod's spell hit,
// realhit::SpellHit). Either way it flies: an art never fizzles because the game has no ammo loaded.
// Both are steered along KunaiArc.h's arc in the world's time. The game's thread (jutsu::GameStep).
namespace tsv::artflight {

// Whether the game can make ammo `ammo` now, as SmokeAtPointGame.h TemplateLoaded (1, 0, -1), but 0
// for one that was made and could not be launched this session.
int Loaded(int ammo);

// Something solid between two points (cm): a wall, the ground, a closed door; not people, not what
// they carry, not breakable props, not the game's invisible walls (none of GroundRay.h kGroundFlags).
// `at` where. False without the rays (none known: never blocked).
bool SolidBetween(const float from[3], const float to[3], float at[3] = nullptr);

struct Ask {
    const char* name = "";       // the art's, for the log (a literal)
    int ammo = -1;               // the game's ammo to fly on; -1: the mod's own
    uintptr_t jin = 0;
    float from[3] = {};          // cm
    float line[3] = {};          // the way it leaves (any length)
    float groundZ = 0.0f;        // the player's feet
    uintptr_t who = 0;           // its enemy, 0 none (straight on)
    float chest[3] = {};         // his chest now
    float speed = 2200.0f;       // cm/s
    float assist = 1.0f;
    float strikes = 1.0f;        // the mod's own hit, of his hits-to-kill floor (RealHit.h SpellHit)
};

struct Flight {
    bool used = false;
    bool own = false;            // the mod's own (no ammo of the game's)
    const char* name = "";
    const char* ownWhy = "";     // own: why not the game's
    uintptr_t jin = 0, object = 0, vtable = 0, who = 0;
    int ammo = -1;
    kunai::Arc arc;
    float strikes = 1.0f;
    float t = 0.0f;              // s since the launch, the world's
    float closest = 1.0e9f;      // cm, to its enemy's chest
    float last[3] = {};          // where it is
    float dir[3] = {1.0f, 0.0f, 0.0f};  // its way, unit
    float before = -1.0f;        // its enemy's health at the launch, -1 not read
    int steered = 0, refused = 0;
};

// Sends it (true, `out` flies); false only for a line or place that means nothing.
bool Launch(const Ask& ask, Flight* out);

struct Ended {
    bool over = false;
    bool hit = false;            // its enemy (the game's ammo: it ended this near him, KunaiArc kHitCm)
    const char* why = "";
    float place[3] = {};         // where (the enemy's chest on a hit)
    bool feetKnown = false;
    float feet[3] = {};          // the enemy's, on a hit
};
// Each camera update, `dt` the world's seconds (0: the world stands still). When it ends, the
// mod's own hit is made here and the enemy's health is read again 0.4 s later, for the log.
Ended Step(Flight* f, float dt);

// Each camera update (any art's): the health lines that are due, and the ammo probe: which fire and
// kunai ammo the world has loaded (a line 3 s into play, and at each change).
void Tick(uintptr_t jin, uint64_t now);

}  // namespace tsv::artflight
