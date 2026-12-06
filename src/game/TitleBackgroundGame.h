#pragma once

#include <string>

// The title menu's background in the Legends red (title_background.txt in the game folder;
// "legends" with no file, "game" in it keeps the katana in the grass as the game has it; the
// pure part is TitleBackground.h, the research docs/MAIN-MENU.md "The Legends background").
// At start, byte-checked: IsTitleWorld (+0x50FD50) and its caller's lea of the game object
// (+0x659EF9). Nothing is hooked or written: the XR thread reads the world's hash each image,
// and while it is the title's, the headset's eye is drawn through the grade
// (render/TitleGrade.h). If a check fails, the title is the game's.
namespace tsv::titlebg {

// Once, from the mod's start.
void Start(const std::wstring& dir, bool safeMode);

// Legends is asked for and the checks matched: the grade's pipeline is worth making.
bool Wanted();

// XR thread, each headset frame: whether the grade is drawn over this image (`playView`: the
// image is shown from the head, so it is gameplay, never the title). Logs each change.
bool GradeNow(bool playView);

}  // namespace tsv::titlebg
