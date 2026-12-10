#include "feature/Features.h"

#include "game/BattlefieldDeadGame.h"
#include "game/ChallengeGame.h"
#include "game/ChiHomuraGame.h"
#include "game/CombatFxProbeGame.h"
#include "game/CutsceneSkipGame.h"
#include "game/FightBlurGame.h"
#include "game/FortressGame.h"
#include "game/GameSound.h"
#include "game/GearGame.h"
#include "game/GrassTouchGame.h"
#include "game/JinBuffsGame.h"
#include "game/LegendsWorldGame.h"
#include "game/MainMenuGame.h"
#include "game/MushinGame.h"
#include "game/OccupationGame.h"
#include "game/OverrunGame.h"
#include "game/PlaceJinGame.h"
#include "game/SkipProbeGame.h"
#include "game/SkipSeekProbe.h"
#include "game/StoryProbeGame.h"
#include "game/StoryStampGame.h"
#include "game/SunshineGame.h"
#include "game/SystemicDumpGame.h"
#include "game/TaskGraphGateGame.h"
#include "game/TutorialsGame.h"
#include "game/WorldLookGame.h"

// The table (docs/FEATURE-BASE.md "Registry"): one line per feature, in run order. A feature
// added later is one class plus one row here; the hub is not touched. `after` holds what an
// ordering comment in the hub used to say; Registry::Validate checks it at the start.
//
// The order is the hub's old hand-written order, for every hook at once: the control thread's
// switch reads and OnSetPose's per-image calls (P2), and OnSteadyBlend's blend calls (P4). A
// row with no hook of a kind does not change that kind's order. tests/feature_order_selftest.cpp
// pins these rows and shows the calls they make are the same calls in the same order.

namespace tsv::feature {

namespace {

void Build(Registry& r) {
    // The story task graph's gate (TaskGraphGateGame.h): its health only; the writers call it.
    r.Add(&taskgate::TableRow());
    // The held A that skips a cutscene: the first switch read and the first image call.
    r.Add(&cutsceneskip::TableRow());
    r.Add(&skipseek::TableRow());
    r.Add(&skipprobe::TableRow());  // its NoteImage runs inside cutsceneskip's
    // The seamless boot and the title menu: one row (MainMenuGame.cpp says why).
    r.Add(&mainmenu::TableRow());
    // The Big Crunch: occupation's funnel first, then the parts that use it.
    r.Add(&occupation::TableRow());
    r.Add(&fortress::TableRow(), {{"occupation"}});
    r.Add(&overrun::TableRow(), {{"occupation"}});
    r.Add(&gear::TableRow());
    r.Add(&battlefield::TableRow());
    // The world look's gate, then what it gates: sunshine's clock and weather, before Mushin's
    // wind and storm (they win while the focus lasts), then legends_world.txt's red, after the
    // storm's writes. The blend runs them in this order (P4).
    r.Add(&worldlook::TableRow());
    r.Add(&sunshine::TableRow(), {{"worldlook"}});
    r.Add(&mushin::TableRow(), {{"sunshine"}});
    r.Add(&legendsworld::TableRow(), {{"worldlook", "mushin"}});
    // Chi-Homura's and grass touch's effects: the blend's last calls (P4).
    r.Add(&chihomura::TableRow());
    r.Add(&grasstouch::TableRow());
    // The fight-start blur: the blend's first call (OnBlendFirst), before the hub's own.
    r.Add(&fightblur::TableRow());
    r.Add(&challenge::TableRow());
    r.Add(&systemicdump::TableRow());
    r.Add(&jinbuffs::TableRow());
    // The story: the probe, the stamp, then what the stamp drives (tutorials, Jin's place).
    r.Add(&storyprobe::TableRow());
    r.Add(&storystamp::TableRow(), {{"storyprobe"}});
    r.Add(&tutorials::TableRow(), {{"storystamp"}});
    r.Add(&placejin::TableRow(), {{"storystamp"}});
    r.Add(&gamesound::TableRow());
    r.Add(&combatfxprobe::TableRow());
}

}  // namespace

Registry& Table() {
    static Registry table;
    static const bool built = (Build(table), true);
    (void)built;
    return table;
}

}  // namespace tsv::feature
