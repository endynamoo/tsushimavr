#pragma once

namespace tsv::focus {

// Makes the game believe its own window is the foreground/active window even
// when the desktop focus is elsewhere. The game pauses itself on focus loss;
// these hooks keep rendering and input alive while OpenCode is in front.
void Start();
void Stop();
void Tick();

}  // namespace tsv::focus
