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
//                   Settle           a new kill needs his place: he lies there, drawn, and takes no more cuts
//   he leaves       End
//
// Whatever fails before his first cut is on the screen ends the Man, and he dies as he did before this was there.
//
// Threads: "slot": the ragdoll slot's lock is held (a pose job or the camera). The bone worker reads only `posing`,
// which has no lock; our worker reads only `cutter`, `rig` and the orders under `orderLock`. Both reach him through a
// slicedraw::Use, and each Use counts in `place.holds`: his place is used again only when none is left.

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
    double lastCut = 0.0;   // and his last
    int heavy[ragdoll::kBodies] = {};  // each body's heaviest solid now (StepApart)
    bool resting = false;   // settled, every piece asleep and the last job's skeleton written: `rest` is it
    Pose rest;

    Posing posing;  // the bone worker's

    // The camera's.
    uintptr_t person = 0;
    bool opened = false, saidOpen = false, saidShown = false, saidFull = false;
    int refusals = 0;
    int goreGroup = -1, gorePart[2] = {};  // his own gore for the faces (DismemberGame.h Gore); -1: none
    bool goreShown = false, goreAsked = false;
    KillBlow kill;           // the stroke that killed him
    Firm firm = Firm::Unknown;
    bool carried = false, saidKill = false;  // it was carried through him; its line is written
    double killedAt = 0.0;   // real s
    double lastNo = 0.0;  // when a stroke that did not cut was last said
    double lastNudge = 0.0;  // and a push of a small piece
    int again = 0;           // times he was opened again (slicedraw::State::missing)
    double againAt = 0.0;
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
    std::atomic<bool> settled{false};
    std::atomic<bool> cancel{false};
    std::atomic<bool> bloody{false};  // the faces of the cuts asked now are his gore's
    std::atomic<bool> bled{false};    // `bloody` is settled for the cuts that wait
    std::atomic<int> pieces{0}, awake{0};
    std::atomic<size_t> cutterBytes{0};  // the cutter's memory (our worker says it)
    Place place;
};

// slice.txt at the mod's start (SliceProbe.cpp Init), before the hooks: with `kill` (and not `kill off`) the draw's
// hooks are made. Later changes (SetFile) turn it off and on and change its numbers; without it at the start, none.
void Start(const std::string& text);
void SetFile(bool exists, const std::string& text);  // the control thread
bool On();
Words Now();

// --- The camera update ---
void NoteBlades(double now);  // each image, before everything else here
// A new Man for a corpse, or null with why (SliceKill.h MakeRoom first). `late`: he waited for his place, so the stroke
// that killed him is over and is not read.
Man* Claim(uintptr_t person, bool late, const KillBlow& kill, char* why, size_t size);
// He lives, and the blade comes at him (`feet`: world cm) or has hurt him (null): made ready for a cut, on our worker.
void Threaten(uintptr_t person, const float feet[3]);
bool Swinging();  // the blades move fast enough for Threaten to look at anybody
int Open();  // men who take cuts
int MostOpen();
// What MakeRoom needs of him that is not the ragdoll's to say.
void SeatOf(Man& m, Seat* s);
// He takes no more cuts and gives his meshes' memory back. False: a cut is still on its way (SeatOf's `idle`).
bool Settle(Man& m, const char* why);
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
// (slot, the camera update) The player's feet, hands and blades against the pieces Shape does not tell of.
int Nudge(Man& m, const Toucher* by, int n, float push);

}  // namespace tsv::slicekill
