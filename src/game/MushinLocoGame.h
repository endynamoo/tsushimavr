#pragma once

// Mushin's native locomotion in the game (MushinLoco.h; mushin.txt "locomotion native";
// docs/MUSHIN.md "Native locomotion").

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::mushinloco {

// Once at start (CameraProbe, after movesolve::Install): the two walks of the skill manager and
// every dt site are checked by their bytes, each logged found or not, and hooked. They do nothing
// unless native is on in Mushin's focus.
void Install(uintptr_t base);

// The control thread (mushin.txt read): "locomotion native" asked (and mushin.txt on).
void SetWanted(bool native);

// The game's thread, each image (mushin::JinTime, after his dilation was set): `focus` Mushin's own
// focus is on (not the standoff's), `real` his real time's factor (1/scale with his share; the
// clock the scope gives his dt reads). Runs the state machine: the before snapshot and log as it
// begins, the per-second log, the after snapshot and the restore's log as it ends.
void Frame(bool focus, float real);

// Any thread: native is on now (in Mushin's focus, asked, its hooks in, no fault).
bool Native();

// Any thread: the speeds below are read outside Mushin's focus too (the arm-swing sprint,
// ArmSprint.h, wants the sprint's speed).
void WantGait(bool want);

// Any thread: his walk/run skill's run and sprint speeds (cm/s, MushinLoco.h Snapshot +0x8C and
// +0x94), read twice a second in Mushin's focus (or while WantGait); false (and 0) when not read.
bool GaitSpeeds(float* run, float* sprint);

// The crouch's probe (Crouch.h, docs/SNEAK.md "Finding the game's crouch"): what his walk/run and
// hero skills say now, to find which of them is the game's crouch [to be seen live]. Any thread;
// false when not read (not installed, no Jin, no walk/run skill).
struct Stance {
    uintptr_t set = 0;      // the walk/run skill's movement set [skill+0x80]
    uint64_t setKey = 0;    // the hero skill's movement-set key [hero+0x670]
    float speed[3] = {};    // the run, walk and sprint speeds (skill +0x8C, +0x90, +0x94)
    int32_t subMode = -1;   // skill +0x60
    int32_t ctlMode = -1;   // the hero skill's controller mode +0x658
    int32_t stance = -1;    // the hero skill's stance +0x660 (2 crouched, 3 standing; Sneak.h GameStance)
};
bool StanceNow(Stance* out);

// Any thread: the calling thread is inside Jin's own skill manager (its think or move walk) while
// native is on. The move solve's turn sites use it (MoveSolveGame.cpp).
bool InJinsScope();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::mushinloco
