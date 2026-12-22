#pragma once

#include <string>

#include "game/InGameMenu.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// "Create your samurai" at the spirit start, the game's side (spirit_creator.txt; the rules in
// SpiritCreator.h, the research in docs/SPIRIT-CREATOR.md). The control thread watches the spirit
// start's end (storystamp::SpiritStartDone), asks the in-game VR menu for the Samurai page and
// follows it until the menu closes; the game's thread notes each play image (the play view up).
namespace tsv::spiritcreator {

// Any thread: the spirit's wake smoke on the shore waits (SpiritGame.cpp), while the moment runs.
bool HoldsWake();

// A play image with the samurai in it came just now (the title, a load and a cutscene: false). Any thread.
bool PlayUp();

// The samurai creator's page content (SamuraiCreatorGame.cpp Content): while the moment is open,
// the line "Create your samurai, then Rise." and the Rise row. Nothing otherwise.
void DecoratePage(ingamemenu::PageContent* page);

// The samurai creator's row handler (SamuraiCreatorGame.cpp Row), first: true when `id` is Rise
// (the moment ends, the menu closes); false for every other row.
bool RiseClicked(const std::string& id, std::string* status);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::spiritcreator
