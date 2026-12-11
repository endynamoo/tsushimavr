#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Mushin's storm, the game's side (docs/MUSHIN.md "The storm"; the rules in MushinStorm.h).
// The owner, 2026-12-06: "When mushin activates make it cloudy and stormy, and make lightning
// strikes hit very close to where all the action is. And then once the sword gets put back in,
// or it gets disabled, everything goes back to normal."
// The night (mushin.txt's "night" words, MushinNight.h) rides on the same calls: the sun goes
// down as the focus begins and comes back as it ends, through the game's own sun override
// (the world's clock untouched); with the storm, a dark stormy night.
namespace tsv::mushin {

// Once at start (CameraProbe, beside InstallLayers): each of the storm's parameters is checked
// by its name in the exe's own table (+0x181E2D0), and the particle spawn by its bytes; one log
// line says what was found. A parameter whose name differs is left out (the rest still work);
// none found: no storm, the focus is as before.
void InstallStorm(uintptr_t base);
// The control thread: mushin.txt's text (its "storm" and "bolts" words, MushinStorm.h Parse).
void SetStormSettings(bool exists, const std::string& text);
// The pose job, as the focus begins (Mushin.cpp, beside the wind's burst): the sky closes.
void StormBegin();
// The pose job, as the focus ends: the game's weather comes back, at once (`quick`: a
// cutscene, a menu, death, a standoff, mushin.txt removed) or over the settings' ease.
void StormEnd(bool quick);
// The game's thread, right after the environment's blend copied its values (CameraProbe.cpp
// OnSteadyBlend, after ApplyWind): the storm's look and the strikes' flashes written into
// `set` while a storm runs; nothing written otherwise, so the game's weather is its own.
void ApplyStorm(uint8_t* set);
// True while Mushin's night holds the game's sun override (sunshine.txt's "sun <h>" then keeps
// its hands off until the night gives it back).
bool NightHoldsSun();
// The game's thread (as ApplyStorm): the storm wrote the last blend (legends_world.txt's red
// gives way to it, LegendsWorldGame.cpp).
bool StormWrites();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): the storm's install.
feature::Feature& StormRow();

}  // namespace tsv::mushin
