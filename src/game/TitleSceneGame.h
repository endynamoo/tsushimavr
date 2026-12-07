#pragma once

#include <string>

// The real Legends menu scene behind the Ghost title menu (title_scene.txt in the game folder,
// off with no file: probe, legends or mission; the pure part is TitleScene.h, the research
// docs/MAIN-MENU.md "The Legends scene behind the title"). At start, byte-checked: RequestWarp
// (+0x918350), WarpForTitleWorld's call to it (+0x50FC52..+0x50FC9B), the world hash's store
// (+0x59C24E..+0x59C287), the warp's state setter (+0x91A3A0), and for legends and mission
// the mission path adder (+0x923B70), Legends' own use of it (+0x864B30) and the two world
// literals. If any differs, nothing is hooked and the title is ghost_title.
namespace tsv::titlescene {

// Once, from the mod's start (before titlebg::Start, which asks ShowsScene).
void Start(const std::wstring& dir, bool safeMode);

// legends or mission is asked for and the checks matched: the title shows (or tries to show)
// Legends' scene, so the red grade of title_background.txt is not drawn.
bool ShowsScene();

}  // namespace tsv::titlescene
