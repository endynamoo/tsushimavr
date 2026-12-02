#pragma once

namespace tsv::input {

struct GamepadState {
    bool a = false;
    bool b = false;
    bool x = false;
    bool y = false;
    bool start = false;
    bool back = false;
    bool leftShoulder = false;
    bool rightShoulder = false;
    bool leftThumb = false;
    bool rightThumb = false;
    bool dpadUp = false;
    bool dpadDown = false;
    bool dpadLeft = false;
    bool dpadRight = false;
    float leftTrigger = 0.0f;
    float rightTrigger = 0.0f;
    float leftStickX = 0.0f;
    float leftStickY = 0.0f;
    float rightStickX = 0.0f;
    float rightStickY = 0.0f;
};

bool Start();
void Stop();
void Update(const GamepadState& state);

// Presses A or B for the player, long enough for the game to see it.
void PressA();
void PressB();
// Holds X (the game's attack) for `ms`: a finisher (RealHit.h).
void PressAttack(unsigned ms);
// When LB or B last went down on the pad, for the game (GetTickCount64), or 0.
unsigned long long LastGuardPress();
// Whether that press was B (a dodge), not LB.
bool LastGuardWasDodge();
// Holds LB for `ms` from now (a longer hold replaces a shorter one). For the game's own
// block and parry, when the real blade meets an attack (BlockHit.h).
void HoldLeftShoulder(unsigned ms);
// Lets go of LB for `gapMs` (whatever the grip does), then holds it for `ms`.
void ReleaseThenHoldLeftShoulder(unsigned gapMs, unsigned ms);
void PulseAttack();
void FocusGame();

}  // namespace tsv::input
