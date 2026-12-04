#pragma once

#include <cstdint>
#include <string>

// Standoffs in VR, the game's side (docs/STANDOFF-PLAN.md, docs/STANDOFF-STATUS.md). The rules
// are in StandoffInput.h. standoffs.txt turns it on (on by default: the owner's rule of
// 2026-12-03, every gameplay feature ships on). The thumb push on the held scabbard, facing
// enemies, starts the game's standoff; its cameras stay in Jin's eyes; the controllers buzz
// on its steps and on the enemy's attack. While the game's CStandoffHelper says a
// standoff waits, the right hand held still on the sheathed hilt (or a still drawn blade)
// holds Y for the player, and a real fast draw-cut lets Y go: the game's own standoff strike,
// judged by the game. The strike then has Jin's body, as the game's finishers do.
//
// The probe (standoff_probe.txt, StandoffProbe.h) is separate and logs only.
namespace tsv::standoff {

// Polled: whether standoffs.txt is there, and its text ("phases 2 3" narrows the wait).
void SetVr(bool exists, const std::string& text);
bool VrOn();

// What the pose job knows of the katana and the right hand, each image (CameraProbe.cpp
// DriveDraw, after the draw by hand).
struct Hands {
    bool known = false;      // the sword's state is known
    bool stored = false;     // in the scabbard, as the player sees it
    bool handle = false;     // the right hand holds its hilt there
    bool held = false;       // drawn, in the right hand
    float pull = 0.0f;       // cm the hand has pulled the hilt away (NativeDraw out.pull)
    float handSpeed = 0.0f;  // the right wrist, cm/s; large when it is not tracked
};

// The pose job, each image: reads the helper's phase (image base `base`), holds or lets go of
// Y, and logs every step as "standoff: ...".
void Drive(uintptr_t base, const Hands& hands);

// The pose job, before the draw by hand: no draw by hand now (NativeDraw Input::standoff).
bool FreezeDraw();

// Any thread: the game's standoff strike has Jin's body now (realhit::Finishing).
bool StrikeHasBody();

// The pose job, as the left stick click goes down with the left hand on the scabbard (the
// thumb push, NativeDraw's koiguchi), before the draw by hand: facing enemies who allow it,
// the click becomes the game's standoff start (D-pad up). Returns whether the click is the
// standoff's (then no draw by hand starts from it); otherwise it is the draw's, as before.
bool ThumbClick(bool scabbard, bool stored);

// The camera's thread (KindOf): while the game starts or runs a standoff, its own cameras are
// the player's, so the view stays in Jin's eyes ("screen" in standoffs.txt: not).
bool KeepView();

}  // namespace tsv::standoff
