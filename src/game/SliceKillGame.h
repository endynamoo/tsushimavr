#pragma once

// A man killed by the player's blade, sliced until the game frees him: the game's side (docs/MESH-SLICING.md stage R2;
// the rules in SliceKill.h). RagdollGame.cpp owns the corpse; a Man here is what one of its slots has besides while his
// body may be cut:
//
//   the kill        Claim            RagdollGame hands the corpse a Man
//   the next jobs   Begin, Carry     the pieces' physics takes the ragdoll's body, whole, and follows it
//   a camera update Strokes          the blades' images against his pieces; a cut is there at once
//                   Follow           his meshes are copied and prepared (SliceDraw.h Open), then cut (Cut)
//   the cut is on   GoApart          from here the ragdoll stands still and the pieces move by themselves
//                   StepApart, Compose, Show
//   he leaves       End
//
// Whatever fails before his first cut is on the screen ends the Man, and he dies as he did before this was there.
//
// Threads: "slot": the ragdoll slot's lock is held (a pose job or the camera). The bone worker reads only `posing`,
// which has no lock; our worker reads only `cutter`, `rig` and the orders under `orderLock`.

#include <atomic>
#include <cstddef>
#include <mutex>
#include <string>
#include <vector>

#include "game/SliceKill.h"

namespace tsv::slicekill {

struct Man {
    // The slot's.
    pieces::Sliced body;
    pieces::StrokeReader reader;
    bool begun = false, apart = false, readKill = false;
    Vec3 anchor;            // world m: `body` is about it
    uint32_t first = 0;     // his whole body's id
    int records = 0;        // of body's, made into orders
    double beganAt = 0.0;   // real s: the killing stroke was read
    double cutAt = 0.0;     // his first cut; 0: none yet
    int heavy[ragdoll::kBodies] = {};  // each body's heaviest solid now (StepApart)

    Posing posing;  // the bone worker's

    // The camera's.
    uintptr_t person = 0;
    bool opened = false, saidShown = false, saidFull = false;
    int refusals = 0;
    double lastNo = 0.0;  // when a stroke that did not cut was last said
    struct Grid {
        bool on = false, had = false;
        int ray = 0;
        Vec3 centre;  // world m
        float reach = 0.0f, spacing = 0.0f;  // m, cm
        float height[kGrid * kGrid] = {};
    } grid;

    // Our worker's; `binds`, `owner` and `roleJoint` are written before the opening is asked.
    std::vector<float> binds;
    std::vector<int8_t> owner;
    int16_t roleJoint[kRoles] = {};
    RoleRig rig;
    Cutter cutter;
    std::mutex orderLock;
    std::vector<Order> orders;
    size_t done = 0;

    std::atomic<bool> closed{false};  // no more cuts
    std::atomic<bool> full{false};    // the palette or a mesh has no room for more
    std::atomic<bool> cancel{false}, working{false};
    std::atomic<int> pieces{0}, awake{0};
    // The pool's.
    bool used = false;
    double freeAt = 0.0;
};

// slice.txt at the mod's start (SliceProbe.cpp Init), before the hooks: with `kill` (and not `kill off`) the draw's
// hooks are made. Later changes (SetFile) turn it off and on and change its numbers; without it at the start, none.
void Start(const std::string& text);
void SetFile(bool exists, const std::string& text);  // the control thread
bool On();
Words Now();

// --- The camera update ---
void NoteBlades(double now);  // each image, before everything else here
// A new Man for a corpse, or null with why. `most`: the ragdoll's own limit.
Man* Claim(uintptr_t person, int most, char* why, size_t size);
int Open();  // how many there are
int MostOpen(int most);
// (slot) This image's strokes against his pieces. Returns the verdicts written; the ones that cut are orders already.
int Strokes(Man& m, double now, pieces::Verdict* out, int most);
// The blade in the last image (world m), for the blood.
bool Blade(int blade, Vec3* hilt, Vec3* tip);
// Opens his meshes, asks for the cuts. Not null: this is why it is over (`m.apart` or not says what he is now).
const char* Follow(Man& m);
// The ground under the pieces: a few rays an update.
void Ground(Man& m, std::mutex& slot, uintptr_t ignore);
// After the slot let him go. His place is used again when nothing can read it any more.
void End(Man* m, const char* why);
void Sweep();

// --- The pose job (slot) ---
bool Begin(Man& m, const ragdoll::Ragdoll& rd, Vec3 anchor, float gravity);
void Carry(Man& m, const ragdoll::Ragdoll& rd);
bool GoApart(Man& m, const ragdoll::Ground& local);  // true from the job the pieces are his body
void StepApart(Man& m, float dt);
// The skeleton the game keeps (his weapon, hat and arrows hang on it): each role from the piece that has it.
bool Compose(Man& m, const Pose& anim, float weight, Pose* out);
void Show(Man& m, const Pose& drawn);          // after Compose
void ShowTogether(Man& m, const Pose& drawn);  // while the ragdoll still has him
// Body b's heaviest solid as a capsule about the anchor; false: none.
bool Shape(Man& m, int b, Vec3* a, Vec3* z, float* radius, Vec3* va, Vec3* vz, float* mass);
bool Push(Man& m, int b, Vec3 at, Vec3 impulse);  // about the anchor, N s

}  // namespace tsv::slicekill
