#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The big jump, the double jump and no fall damage, the game side (jump.txt; the rules in
// BigJump.h, the research in docs/JUMP.md). Shipped on: x2.5 the game's jump height, one double
// jump in the air on A (as high as a game jump), no fall damage.
namespace tsv::bigjump {

// jump.txt in `dir` (the game folder), live; puts the hooks in the first time it is on.
// Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Each image of the main view, on the game's thread: his ground speed (for the carry) and each
// jump's landing height, logged.
void NoteImage(uintptr_t jin, bool gameplay);

// The XR thread, each frame, with the A the game would get (already off in a menu): the A the
// game gets. A press in the air in a jump asks the double jump and is kept from the game.
bool XrA(bool a);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::bigjump
