#pragma once

#include <cstddef>
#include <cstdint>

#include "game/Decap.h"

// Decapitation stages 2 and 3 (Decap.h, docs/DECAPITATION.md): the game's side. dismember.txt's
// neck kill (DismemberGame.cpp, the mod's own head) hands his head here: Take maps his head block
// by name, plans the flight (one ground ray at the landing, on the camera update) and takes one of
// 8 slots keyed by his pose job's output ([person+0x278]+0x40). The pose hook (+0xB2E6AC, after
// hit_react's) moves the block along the flight every job and writes it into his model pose. The
// camera update checks that the write shows in his palette (once: a write that does not show
// turns the flight off until the game restarts, and every flying head is hidden as stage 1 hides
// it), logs the landing and the rest, bleeds the stump, and hands any head that cannot fly (or
// stops flying while he is still there) back to dismember to be hidden. No game assets, no spawns.
namespace tsv::decap {

void Install(uintptr_t base);
void Remove();

// The neck kill, as dismember has it. Places in the world (cm), motion in cm/s.
struct Cut {
    uintptr_t person = 0;
    uintptr_t jin = 0;
    int skull = -1;      // his c_head joint
    int neck = -1;       // his neck's base joint (c_neck1 ...), or -1
    // "The head's neck closed" (Decap.h), by name, -1 where his rig has none: c_neck, c_spine3, and his
    // shoulders (l_shoulder, r_shoulder) and elbows (l_forearm, r_forearm), left first.
    int root = -1;
    int spine = -1;
    int shoulder[2] = {-1, -1};
    int elbow[2] = {-1, -1};
    float move[3] = {};  // the blade's motion where it met
    float blade[3] = {}; // hilt to tip
    unsigned swing = 0;
    const char* archetype = "unknown";
};

// The camera update: whether puppet heads may fly now (installed, `head_fly puppet`, the write not
// shown to fail). `why` gets the reason when not.
bool CanFly(const Settings& s, char* why, size_t size);
// The camera update: his head flies. True: taken (the caller shows the stump and leaves his head
// groups shown); `text` gets the flight for the log. False: refused, `text` the reason (the caller
// hides the head as stage 1 does). `ignore`: the game's ground filter's (GroundRay.h).
bool Take(const Cut& cut, const Settings& s, uintptr_t ignore, char* text, size_t size);
// The camera update: the neck bleeds (Settings.bleed): two spots of the game's blood at the cut now,
// then pulses at the stump for `bleed_ms`; with the game's Blood option on (`bloodOption` 1) and
// `head_spray on`, the game's blood particle system on his chest's joint at the cut and at each
// pulse, and on the flying head (`flying`, `head_trail on`) for the first pulses. `text` gets what
// was done, for the HEAD off line.
void Bleed(const Cut& cut, const Settings& s, bool flying, int bloodOption, char* text, size_t size);
// The camera update: the write check, the landings, the stump's pulses, slots given back.
void Step(uint64_t now);
// The camera update, after Step: a head that will not fly after all (its slot given back while he
// is still there): dismember hides it. False when none waits.
bool NextHide(uintptr_t* person, char* why, size_t size);
// The pose hook, for every job but Jin's and a known horse's (any worker thread): one atomic load
// unless a flying head's job.
void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output);

// The flight for a neck kill, shared by both flying heads: the launch from his skull (`skull`, his
// joint) now, along the blade and away from the player, and one ray at the planned landing (the
// camera update). False when his skull's place is not read (`ground` the reason); else `ground`
// says where the ground came from.
bool PlanFlight(const Cut& cut, const Settings& s, uintptr_t ignore, int skull, Launch* l, Flight* f, float* speed,
                char* ground, size_t size);
// The camera update: his head is hidden on his body after all (dismember's HideAfterAll, after
// Step), for a flying head given back while he is still there.
void HideLater(uintptr_t person, const char* why);
// The camera update, after Step: groups of a flying head to hide on his body after all (its
// simulated gear, when it cannot be drawn rigid on the flying head: Decap.h "The head's simulated
// gear"). False when none waits. `groups` holds `most`.
bool NextGroupHide(uintptr_t* person, uint16_t* groups, int* count, int most, char* why, size_t size);

// `head_fly fragment` (Decap.h "The head's own palette"; flying-head, 2026-12-14): his head's own
// meshes drawn with a palette of their own, so the clean stump stays on his body and the head flies.
namespace fragment {

// One of his shown head, hair or gear groups: its index, its hash (the game's name hash of
// "<mesh>_grp", 0 unread), its mesh range (parts) and its children.
struct Group {
    uint16_t index = 0;
    uint64_t hash = 0;
    uint16_t mesh[2] = {};
    int32_t children = 0;
};

// The hooks, found by their bytes (the start of the game).
void Install(uintptr_t base);
void Remove();
// The camera update: whether a head can fly so now (the four hooks made). `why` when not.
bool CanFly(const Settings& s, char* why, size_t size);
// The camera update: his head flies. True: taken; `hide` gets the groups (of `groups`) to hide all
// the same (a part that cannot be drawn from the head's palette, or children), the caller shows the
// stump and hides those. False: refused (the caller hides the head as `clean` does). `text` the log's.
bool Take(const Cut& cut, const Settings& s, uintptr_t ignore, const Group* groups, int count, uint16_t* hide,
          int* hideCount, char* text, size_t size);
// The camera update: the checks (each head drawn from its palette, else hidden), the landings.
void Step(uint64_t now);

// For whole-body slicing (SliceDraw.h), whose pieces read a palette of their own by the same hooks: whether they
// are made; a palette of `rows` made as the game makes one (kept for good), a holder's index in the descriptor heap,
// and rows put in it with the frame's copies. False (or -1) on a fault. And whether `part` of `binding` is a flying
// head's or its cap's already.
bool PaletteReady();
bool MakePalette(Holder* h, int32_t rows);
int32_t PaletteIndex(Holder* h);
bool UploadRows(const void* rows, uint32_t bytes, const Holder& to);
bool PartTaken(uintptr_t binding, int part);
// Headwear's draw sites A/B, for each record while a head flies (any render thread): its binding,
// part and pass (1 main, 2 shadow, 3 other, 0 unknown). The main view's census (Decap.h Census).
void NoteSiteRecord(uintptr_t binding, uintptr_t part, int pass);

// What is stuck in a flying head (StuckFollow.h FollowHead): its skull joint, the skull's world
// matrix in his palette (16 floats by rows) when the head's rows were kept at the cut, and the
// flight's move since then (x -> R x + t). False when `person` has no head flying from its own
// palette now (not taken, its rows not kept yet, or given back). Any thread.
struct HeadNow {
    int skull = -1;
    float skullKept[16] = {};
    Move move;
};
bool HeadNowOf(uintptr_t person, HeadNow* out);

// "The head's neck closed" (Decap.h). All of these on the camera update.
// One arm's gore cap: its group, its mesh range and its measures; `usable` while that arm is on.
struct CapGroup {
    const NeckCap* cap = nullptr;
    uint16_t group = 0;
    uint16_t mesh[2] = {};
    bool usable = false;
};
// Right after Take: `caps` (by arm, left first) put on the flying head's neck and, with `bodyOpen` (no
// neck stump), on his body's. True: `plan` says which the caller shows now. `text` the log's, or why not.
bool CloseNeck(const Cut& cut, const Settings& s, const CapGroup caps[2], bool bodyOpen, CapPlan* plan, char* text,
               size_t size);
// The live words, every update.
void Tune(const Settings& s);
// How `person`'s caps are used: per arm 0 not, 1 under the head, 2 on his body; and the draws of them
// that used no palette of his. False when he has no slot.
struct CapUse {
    int use[2] = {};
    uint32_t standIns = 0;
};
bool CapsOf(uintptr_t person, CapUse* out);
void UseCap(uintptr_t person, int arm, int use);

}  // namespace fragment

}  // namespace tsv::decap
