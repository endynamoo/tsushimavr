#pragma once

#include <cstdint>
#include <string>

#include "game/ChiHomura.h"
#include "render/FlameMath.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// With urami.txt there (shipped: UramiGame.h), this fire is Urami's: the same toggle, hold, sign,
// cost and flame on the blade, with no life steal and no fire round the body (Urami.h AdjustChi).
//
// Chi-Homura, the game's side (docs/CHI-HOMURA.md). The rules are in ChiHomura.h. chi_homura.txt
// is a development switch: on with no file, "off" in it turns it off, its words tune it.
//
// The threads: the pose job (CameraProbe.cpp, after Kage-Kubi) publishes the pose and runs the
// burn's clock (Drive); the pad's (HeadTracking.cpp) takes the right stick click while the pose
// is held (TakeClick); the game's thread spawns and stops the effects (GameTick, from the steady
// blend hook) and drains each landed hit (OnDamage, from HitLog's damage hook).
namespace tsv::chihomura {

// At start: the game's particle code checked by its bytes (logged found / not found).
void Install(uintptr_t base);
// At unload: the effects stopped, the probe's hook removed.
void Remove();

// The control thread: whether chi_homura.txt is there, and its text.
void SetSettings(bool exists, const std::string& text);
Settings Current();

// The pose job's view of the hands each image.
struct Hands {
    WeaponClass weapon = kKatanaClass;  // the weapon these grips are on (IsKatanaClass)
    bool known = false;        // the sword's state is known
    bool scabbard = false;     // the left grip holds the scabbard
    bool hilt = false;         // the right grip holds the hilt (NativeDraw's hold[1])
    bool held = false;         // the katana is drawn, in the hand
    bool stored = false;       // the katana is in its scabbard (stored or sheathed)
    bool inScabbard = false;   // the blade is in it: stored, sheathed, being drawn or sliding
    bool katanaRight = true;   // the katana is the right hand's (not dual wield's left)
    bool grip[2] = {};         // the sword's grips pressed (left, right)
    float reach[2] = {-1.0f, -1.0f};  // cm from each hand to where it takes hold (NativeDraw)
    RightHand right;           // what the right hand holds (`gesture trigger`: a sword-class weapon)
};

// The pose job, each image: the pose published for the pad, a click waiting checked (the gate,
// the Resolve), the burn's end watched.
void Drive(uintptr_t base, const Hands& hands, bool riding);

// The pose job: another feature took this right trigger press (the dual wield pinch took the
// tanto with it): the sword's trigger hold waits for the trigger to be let go. `by` is logged.
void TriggerSpent(const char* by);

// The pad's thread, as the right stick click's tap begins: whether it is Chi-Homura's (the
// switch on, the pose held). Then neither the crouch nor Kage-Kubi gets it.
bool TakeClick();

// The XR thread: the hand signs cast it (hand_signs.txt `chi_homura`, Jutsu.h): lit as the R3
// click lights it, but with no pose (the hands are empty in the seal stance; the blade burns once
// drawn). Its own gate still decides (cost, cooldown, a cutscene...). False: chi_homura.txt off.
// `power` (Jutsu.h PowerOf): an empowered (two-hand) cast steals more of each hit back (the heal).
bool CastFromSign(float power = 1.0f);

// Any thread: it goes out at the pose job's next image (Urami: no Ki left for a burst). `why` a
// literal, for the log. Nothing when it does not burn.
void Douse(const char* why);
// Any thread: the burn's power (CastFromSign's; 1 from the sword's hold).
float BurnPower();

// The game's thread, each tick (the steady blend hook): the effects started, kept, stopped.
void GameTick();

// The game's thread, at the start of the game's damage function (+0x694180(target, hit)): a hit
// Jin lands while it burns gives him back a share of the health it took.
void OnDamage(uintptr_t target, uintptr_t hit);

// Any thread: it burns now.
bool Active();

// The pose job, each image the game has Jin's body (a pair, a finisher: the draw is not posed
// then, so Drive is not called): the burn is not taken for a stalled pose job. Before
// 2026-12-10 every kill move ended it after 1 s ("ENDS (the pose job stalled)", 32 times in
// the log of 2026-12-10).
void PoseJobAlive();

// The pose job, each image (CameraProbe.cpp, beside the sparks): our own fire (`fx own|both`, or
// `fx game` while no game psys burns on the blade) in the world: tongues along the drawn blade
// and round Jin, the flare as it lights and the fade as it goes out. False: nothing to draw.
bool FlameScene(uint64_t now, flame::Scene* out);
// --- A particle system started once, for other features (spirit.txt's spawn smoke) -------------
// The game's thread (a blend): the psys named `hash` found as the aura's is (Jin's tables, then
// the katana's, his things, a live one, then the global scan: PsysLookupGame.h) and started on
// `entity` with the game's TriggerPsys (+0x747E30). `where` gets the log's text (where it was
// found, or why not). Returns 1 started (`*object` and `*kept` for PsysLetGo), 0 not found, 2 not
// found while the global scan runs or was just asked (try again), -1 the psys code not found
// (another build), -2 the game's call failed.
int PsysPlayOnce(uintptr_t jin, uintptr_t entity, uint64_t hash, uintptr_t* object, bool* kept,
                 char* where, size_t whereSize);
// The game's thread: the psys RESOURCE `res` (kind 0x3C8, checked at +0x10) started on `entity`
// with the game's TriggerPsys (+0x747E30), as PsysPlayOnce does once it found one (the spirit's
// Legends spawn-in, SpiritFxGame.cpp). 1 started (`*object`, `*kept` for PsysLetGo), 0 not a psys,
// -1 the psys code not found, -2 the game's call failed.
int PsysPlayResource(uintptr_t entity, uintptr_t res, uintptr_t* object, bool* kept);
// The game's thread: a psys PsysPlayOnce started given back (its count; never stopped: it plays
// out). False when it could not be.
bool PsysLetGo(uintptr_t object, bool kept);

// The game's thread: the game's audio cue `id` (its 64-bit name hash, as `sound <hex>`) played
// once at `at` (the world, cm) with `owner` (Jin) as its owner, through the audio spawn
// +0x5B4600; a looping one is stopped at once. -1 the audio code not found (another build), 0
// the game made nothing (an unknown cue, or its code faulted), 1 played.
int SoundPlayOnce(uintptr_t owner, uint64_t id, const float at[3]);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P4,
// P3): its install and removal, and the blend's GameTick.
feature::Feature& TableRow();

}  // namespace tsv::chihomura
