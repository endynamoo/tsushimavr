#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The game's own quick-fire ammo made at a point with no throw (SmokeAtPoint.h, the rules and
// the addresses): Kage-Kubi's smoke bomb. Found at the start (the log says found or not);
// not found, Spawn makes nothing and Kage-Kubi throws the smoke bomb the old way.
namespace tsv::smokeatpoint {

// At the start (CameraProbe.cpp): finds the spawn and the fuse, and logs what it found.
void Install(uintptr_t base);

// Whether the spawn was found; `fused`: and the bomb's fuse with it.
bool Ready(bool* fused = nullptr);

// The game's thread only (RealHit's camera update, where Kage-Kubi's run is): makes quick-fire
// ammo `ammo` (0 to 30; the smoke bomb 19) at `place` (cm, the world) raised by `lift`, and a
// bomb is fused to go off `fuse` seconds from now. `why` for the log. Returns the object, or 0
// (not found, a place not sane, the game made nothing, or its code faulted: then never again).
// `silent`: its own sounds (the pop, the hiss) dropped for SmokeAtPoint.h kMuteMs (Muted()).
uintptr_t Spawn(int ammo, const float place[3], float lift, float fuse, const char* why,
                bool silent = false);

// A far signal (SmokeAtPoint.h "A far signal"): SignalBombs(level) silent smoke bombs one above
// the other at `place`. The game's thread. Returns how many were made.
int SignalColumn(const float place[3], int level, const char* why);

// Any thread (the game's audio spawn hook, SpiritGame.cpp): whether `owner` is a silent bomb made
// in the last kMuteMs (its sounds are dropped). MutedDrops: how many sounds were dropped so far.
bool Muted(uint64_t owner);
uint32_t MutedDrops();

// Any thread, each image (Kage-Kubi's Drive): logs what the made ammo did (started, set off,
// or not) at about 0.25 s and at the end (at most 2 s).
void Watch();

// --- A torso gadget thrown from the hand (SmokeAtPoint.h "Thrown from the hand") -------------

// The direct throw can be made: the spawn, the owner, both launches and the velocity setter
// were found, and the game's code never faulted. False: the old throw (the quick-fire tool, RB).
bool ThrowReady();

struct ThrowAsk {
    int ammo = -1;               // 18 the kunai, 19 the smoke bomb, 20 the sticky bomb
    float place[3] = {};         // cm, the world: where the hand let go of it
    float line[3] = {};          // the hand's line, game space (any length)
    float least = 1400.0f;       // cm/s it leaves at, at least (TorsoGadgets.h ThrowSpeed)
    float groundZ = 0.0f;        // Jin's feet (cm): a bomb's backstop fuse is where it lands
    uintptr_t thrower = 0;       // Jin (CHero): its owner, and his KunaiDamage
    // 2026-12-15 (the Oni's abilities, OniAbilities.h): another thrower (an Oni) aims its own.
    float exactSpeed = 0.0f;     // > 0: launched at exactly this (cm/s; a lob solved for its target)
    float bulletDamage = -1.0f;  // an arrow's hit when its template sets none: < 0 Jin's KunaiDamage
    const char* label = nullptr; // the log's (Watch): "gadget throw" when not given
};

struct ThrowMade {
    uintptr_t object = 0;        // 0: nothing made (`fail` says why)
    const char* fail = "";
    int classId = -1;
    float velocity[3] = {};      // cm/s, as launched
    float speed = 0.0f;
    float ownSpeed = 0.0f;       // its +0x650, and a bomb's throw speed +0x780
    float throwSpeed = 0.0f;
    bool owner = false;          // +0x5A0 is the thrower
    int attack = 0;              // the kunai's hit: 0 not set, 1 set to KunaiDamage, 2 its own
    float damage = 0.0f;
    bool launched = false;       // +0x678
    bool velocityKept = true;    // the launch kept it (else it was given again after)
    bool started = false;        // the world's started bit (+0xE2 & 4) right after
    float fuse = -1.0f;          // a bomb's backstop fuse (s), -1 none
};

// The game's thread (the camera update): makes `ask.ammo` at the hand, Jin its owner, the
// kunai's damage his, and launches it along the hand. Logged by the caller; failures say why.
ThrowMade Throw(const ThrowAsk& ask);

// Whether the spawn can make ammo `ammo` now: 1 its template is loaded (the game's global object
// slot the spawn reads holds one), 0 not (the spawn would make nothing), -1 not known (the spawn
// not found, or a kind with no slot). Read only, any thread.
int TemplateLoaded(int ammo);

// The ammo Throw is launching now (its launch passes the mod's launch hook: leave it), or 0.
uintptr_t Launching();

// A made ammo steered in flight (the onryō's arts: Onibi's fire, Tsukumo's spirit kunai, each
// along KunaiArc.h's arc): its velocity (cm/s) given through the game's own setter, only when its
// vtable holds the one the direct throw found. False when not (or it faulted). The game's thread.
bool SetVelocity(uintptr_t object, const float velocity[3]);

// Jin's count of craft kind `kind` (15 to 17) lowered by one through the game's own adjust, so
// the HUD's counter follows (false: the adjust not found, or it faulted). The game's thread.
bool Spend(uintptr_t jin, int kind);
// The same adjust by any `delta` (gear.txt: a pouch equipped fills Jin's count, GearGame.h).
bool Adjust(uintptr_t jin, int kind, int delta);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::smokeatpoint
