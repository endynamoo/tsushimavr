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
void PulseAttack();
void FocusGame();

}  // namespace tsv::input
