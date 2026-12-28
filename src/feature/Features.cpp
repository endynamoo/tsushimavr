#include "feature/Features.h"

#include "game/ArrowDeflect.h"
#include "game/BattlefieldDeadGame.h"
#include "game/SpawnZonesGame.h"
#include "game/BigJumpGame.h"
#include "game/BlockHit.h"
#include "game/BloodGame.h"
#include "game/CampaignGame.h"
#include "game/ChallengeGame.h"
#include "game/ChiHomuraGame.h"
#include "game/CombatArbiter.h"
#include "game/CombatFxProbeGame.h"
#include "game/CorpseProbeGame.h"
#include "game/CraftBank.h"
#include "game/CutsceneSkipGame.h"
#include "game/DamagePowerGame.h"
#include "game/DeathProbeGame.h"
#include "game/DismemberGame.h"
#include "game/DodgeWindowGame.h"
#include "game/EconomyGame.h"
#include "game/EnemyDefendGame.h"
#include "game/EnemyDodge.h"
#include "game/EnemyReactionGame.h"
#include "game/EnemyWeaponProbeGame.h"
#include "game/EquipmentGame.h"
#include "game/FakeAttack.h"
#include "game/FightBlurGame.h"
#include "game/FollowerProbe.h"
#include "game/FollowersGame.h"
#include "game/ForeignWeaponGame.h"
#include "game/FortressGame.h"
#include "game/RaidsGame.h"
#include "game/RaikenGame.h"
#include "game/IbukiGame.h"
#include "game/GameSound.h"
#include "game/GameInventoryGame.h"
#include "game/GashGame.h"
#include "game/GearGame.h"
#include "game/GhostClones.h"
#include "game/GrassTouchGame.h"
#include "game/GroundRay.h"
#include "game/HandInteractGame.h"
#include "game/WalkupGame.h"
#include "game/HeadwearGame.h"
#include "game/HitLog.h"
#include "game/HitReactGame.h"
#include "game/HitsToKillGame.h"
#include "game/InfiniteResolveGame.h"
#include "game/ItemBannerGame.h"
#include "game/JinBuffsGame.h"
#include "game/JutsuGame.h"
#include "game/LegendsEnemiesGame.h"
#include "game/LegendsWorldGame.h"
#include "game/LungeGame.h"
#include "game/AppearanceGame.h"
#include "game/SamuraiCreatorGame.h"
#include "game/MainMenuGame.h"
#include "game/MoreAttackers.h"
#include "game/MoreEnemies.h"
#include "game/MoveSolveGame.h"
#include "game/MushinGame.h"
#include "game/MushinLocoGame.h"
#include "game/MushinStormGame.h"
#include "game/NoGlintsGame.h"
#include "game/OccupationGame.h"
#include "game/OverrunGame.h"
#include "game/PlaceJinGame.h"
#include "game/RagdollGame.h"
#include "game/RealHit.h"
#include "game/RoomMove.h"
#include "game/SeamlessBootGame.h"
#include "game/SkipProbeGame.h"
#include "game/SkipSeekProbe.h"
#include "game/SmokeAtPointGame.h"
#include "game/SpiritCreatorGame.h"
#include "game/ReinforceGame.h"
#include "game/VillagesCaptureGame.h"
#include "game/VillagesGame.h"
#include "game/SpiritGame.h"
#include "game/SneakNotice.h"
#include "game/StandoffProbe.h"
#include "game/StoryProbeGame.h"
#include "game/StoryStampGame.h"
#include "game/SunshineGame.h"
#include "game/SyncStereoGame.h"
#include "game/StereoProfileGame.h"
#include "game/SystemicDumpGame.h"
#include "game/TerritoryGame.h"
#include "game/FortressReactGame.h"
#include "game/QuestsGame.h"
#include "game/TaskGraphGateGame.h"
#include "game/TutorialsGame.h"
#include "game/WarTableGame.h"
#include "game/WorldLookGame.h"
#include "render/UpscaleGame.h"
#include "xr/DebugPanelLayer.h"
#include "xr/Fade.h"

// The table (docs/FEATURE-BASE.md "Registry"): one line per feature, in run order. A feature
// added later is one class plus one row here; the hub is not touched. `after` holds what an
// ordering comment in the hub used to say; Registry::Validate checks it at the start.
//
// The order is the hub's old hand-written order, for every hook at once: the control thread's
// switch reads and OnSetPose's per-image calls (P2), OnSteadyBlend's blend calls (P4), and
// Start()'s installs (P3), and OnSetPose's body steps (P5). A row with no hook of a kind does
// not change that kind's order.
//
// Installs go by stage first (`.stage`, Feature.h InstallStage: the point in Start() among the
// hub's own hooks where the feature's Install was called before), then table order; the
// removal at Stop() is the reverse of the install order. A row names no stage when it installs
// nothing of its own (BeforeHooks). The body steps go by point (`.body`, Feature.h BodyPoint:
// the place among the hub's own body code where the call was made before), then table order.
// The XR thread's rows (P6) are installed from xr::Start (InstallStage::XrThread) and run at
// the XR frame's points (`.xr`, Feature.h XrPoint), then table order.
// tests/feature_order_selftest.cpp pins these rows and shows the calls they make are the same
// calls in the same order.

namespace tsv::feature {

namespace {

void Build(Registry& r) {
    constexpr InstallStage kArrowCounts = InstallStage::AfterArrowCounts;
    constexpr InstallStage kGadgetCounts = InstallStage::AfterGadgetCounts;
    constexpr InstallStage kBlendHook = InstallStage::AfterBlendHook;
    constexpr InstallStage kSwordTimer = InstallStage::AfterSwordTimer;
    constexpr BodyPoint kJin = BodyPoint::AfterJin;
    constexpr BodyPoint kDash = BodyPoint::AfterDash;
    constexpr BodyPoint kGadgets = BodyPoint::AfterGadgets;
    constexpr BodyPoint kGaze = BodyPoint::AfterGaze;
    constexpr InstallStage kXrThread = InstallStage::XrThread;
    constexpr XrPoint kViews = XrPoint::AfterViews;
    constexpr XrPoint kEndFrame = XrPoint::AfterEndFrame;
    // The control thread's points (P7, Feature.h SwitchPoint): `.reads`, by their bare names.
    using enum SwitchPoint;
    // The story task graph's gate (TaskGraphGateGame.h): its health only; the writers call it.
    r.Add(&taskgate::TableRow());
    // The held A that skips a cutscene: the first switch read and the first image call.
    r.Add(&cutsceneskip::TableRow());
    r.Add(&skipseek::TableRow());
    r.Add(&skipprobe::TableRow());  // its NoteImage runs inside cutsceneskip's
    // The seamless boot and the title menu: one row (MainMenuGame.cpp says why). The seamless
    // boot's arrival is the body block's first step.
    r.Add(&mainmenu::TableRow(), {.body = kJin});
    // The Big Crunch: occupation's funnel first, then the parts that use it.
    r.Add(&occupation::TableRow());
    r.Add(&fortress::TableRow(), {{"occupation"}});
    // Raids (0.2c, Raids.h): after the fortress loop, whose counter-attack and retake they use.
    r.Add(&raids::TableRow(), {{"fortress"}});
    r.Add(&overrun::TableRow(), {{"occupation"}});
    // 0.2b liberation and the territory book (TerritoryGame.h): after the parts that put the
    // game's camps back and garrison its towns, which ask the book what is freed.
    r.Add(&territory::TableRow(), {{"occupation", "fortress", "overrun"}});
    // Fortress reactions (FortressReactGame.h): after the book's loop, whose moves they react to.
    r.Add(&fortressreact::TableRow(), {{"territory"}});
    // The quest book and the war phase (QuestsGame.h): after fortress_react, whose levels and the
    // book's moves it reads.
    r.Add(&quests::TableRow(), {{"fortress_react"}});
    r.Add(&battlefield::TableRow());
    // Spawn zones (SpawnZonesGame.h): after the book's loop and its reactions, whose places and
    // fortify levels it reads; beside the battlefield's dead pool, whose busy draws it swaps.
    r.Add(&spawnzones::TableRow(), {{"liberation", "fortress_react"}});
    // The world look's gate, then what it gates: sunshine's clock and weather, before Mushin's
    // wind and storm (they win while the focus lasts), then legends_world.txt's red, after the
    // storm's writes. The blend runs them in this order (P4). Mushin's installs are rows of
    // their own: they go before sunshine's at Start(), but the blend runs sunshine first.
    r.Add(&worldlook::TableRow());
    r.Add(&mushin::LayersRow(), {.stage = kBlendHook});
    r.Add(&movesolve::TableRow(), {.stage = kBlendHook, .reads = {AfterMushinLayers}});
    r.Add(&mushinloco::TableRow(), {.stage = kBlendHook});
    r.Add(&mushin::StormRow(), {.stage = kBlendHook});
    r.Add(&sunshine::TableRow(), {.after = {"worldlook"}, .stage = kBlendHook, .reads = {AfterMushin}});
    r.Add(&mushin::TableRow(), {.after = {"sunshine"}, .reads = {AfterChallenge, AfterFightBlur, AfterMushinLock}});
    r.Add(&syncstereo::TableRow(), {.stage = kBlendHook});
    // Native stereo's own profile (StereoProfile.h): the sun cascades' hook; the hub's foliage and
    // shadow reads apply its file.
    r.Add(&stereoprofile::TableRow(), {.stage = kBlendHook});
    r.Add(&upscale::TableRow(), {.stage = kBlendHook});
    r.Add(&legendsworld::TableRow(), {.after = {"worldlook", "mushin"}, .reads = {AfterMushin}});
    // Chi-Homura's and grass touch's effects: the blend's last calls (P4); installed with the
    // smoke bomb and the Legends enemies (whose row is after the horde's, below), before the
    // blend's hook goes in.
    r.Add(&smokeatpoint::TableRow(), {.stage = kGadgetCounts});
    r.Add(&chihomura::TableRow(), {.stage = kGadgetCounts, .reads = {AfterIai}});
    r.Add(&grasstouch::TableRow(), {.stage = kGadgetCounts, .reads = {AfterIai}});
    // Raiken's electricity on Jin's joints (RaikenGame.h): the same particle code, after grass touch.
    r.Add(&raiken::TableRow(), {.stage = kGadgetCounts, .reads = {AfterIai}});
    // Ibuki's wind pulse (IbukiGame.h): the same particle code, after Raiken's; its gust is the
    // blend's last wind write, so it wins over Mushin's for its second and a half.
    r.Add(&ibuki::TableRow(), {.stage = kGadgetCounts, .reads = {AfterIai}});
    // The fight-start blur: the blend's first call (OnBlendFirst), before the hub's own.
    r.Add(&fightblur::TableRow(), {.reads = {AfterMushin}});
    r.Add(&challenge::TableRow(), {.reads = {AfterTanto}});
    // Resolve and the glints: installed after the bow's arrow counts.
    r.Add(&infiniteresolve::TableRow(), {.stage = kArrowCounts, .body = kGaze, .reads = {AfterInfiniteArrows}});
    r.Add(&noglints::TableRow(), {.stage = kArrowCounts, .reads = {AfterInfiniteArrows}});
    // Combat, the body and the enemies: installed after the sword's timer, in this order. gear
    // sits here for its install; its switch read keeps its place (no row between overrun and
    // here reads at its point, AfterViewNear). The control thread's reads at the other points
    // (P7, `.reads`) go in table order within a point: the hub's order needed a point each
    // where the next feature's reads came earlier in the table (Feature.h SwitchPoint).
    r.Add(&groundray::TableRow(), {.stage = kSwordTimer});
    r.Add(&roommove::TableRow(), {.stage = kSwordTimer, .reads = {AfterGuardBreak}});
    // The body block after the hub's DashGround (P5): the hit log's samples, then the combat
    // arbiter (who has Jin's body now) before the swing path asks it, then the swing path.
    r.Add(&hitlog::SampleRow(), {.body = kDash});
    r.Add(&arbiter::TableRow(), {.body = kDash, .reads = {AfterFakeAttack}});
    r.Add(&realhit::TableRow(), {.after = {"arbiter"},
                                 .stage = kSwordTimer,
                                 .body = kDash,
                                 .reads = {AfterPhysicalBlocks, AfterCombatPace, AfterArrowAssist, AfterReactions,
                                           AfterHandToHand, AfterKageKubi, AfterMushinLock, AfterPoleParry}});
    r.Add(&damagepower::TableRow(), {.stage = kSwordTimer, .reads = {AfterCombatPace}});
    r.Add(&hitskill::TableRow(), {.stage = kSwordTimer, .reads = {AfterCombatPace}});
    r.Add(&gear::TableRow(), {.stage = kSwordTimer});
    r.Add(&equipment::TableRow(), {.stage = kSwordTimer, .reads = {AfterNoKatana}});
    // The body block after the hub's ThrowReleasedGadgets (P5): dismember, the blade wipe (a
    // row of its own: gash's install comes after blood's), the death probe, the ragdoll, the
    // enemies' weapons, a taken one, and the sparks' log (blockhit's row).
    r.Add(&dismember::TableRow(), {.stage = kSwordTimer, .body = kGadgets, .reads = {AfterCombatPace}});
    r.Add(&gash::WipeRow(), {.body = kGadgets});
    r.Add(&deathprobe::TableRow(), {.stage = kSwordTimer, .body = kGadgets, .reads = {AfterCombatPace}});
    r.Add(&handinteract::TableRow(), {.stage = kSwordTimer});
    // walkup.txt (Walkup.h): the script's btnk natives (the bamboo strike by cuts, the probe),
    // bamboo repeat.
    r.Add(&walkup::TableRow(), {.stage = kSwordTimer});
    r.Add(&ragdoll::TableRow(), {.stage = kSwordTimer, .body = kGadgets, .reads = {AfterCombatPace}});
    r.Add(&hitreact::TableRow(), {.stage = kSwordTimer, .body = kGadgets, .reads = {AfterCombatPace}});
    r.Add(&enemyweapons::TableRow(), {.stage = kSwordTimer, .body = kGadgets, .reads = {AfterCombatPace}});
    // foreignweapon's removal gives a taken weapon back through enemyweapons, and its step
    // follows enemyweapons' (it reads its `take`): so after it.
    r.Add(&foreignweapon::TableRow(), {.after = {"enemyweapons"}, .stage = kSwordTimer, .body = kGadgets});
    r.Add(&blood::TableRow(), {.stage = kSwordTimer, .reads = {AfterCombatPace}});
    r.Add(&gash::TableRow(), {.stage = kSwordTimer, .reads = {AfterCombatPace}});
    r.Add(&headwear::TableRow(), {.stage = kSwordTimer, .reads = {AfterCombatPace}});
    r.Add(&enemydodge::TableRow(), {.stage = kSwordTimer, .reads = {AfterArrowAssist}});
    // The game's perfect-dodge window, widened (dodge_counter.txt `dodge_window`, read by realhit).
    r.Add(&dodgewindow::TableRow(), {.stage = kSwordTimer});
    // enemydefend watches enemydodge's nodes (and lets go of them in its removal).
    r.Add(&enemydefend::TableRow(), {.after = {"enemydodge"}, .stage = kSwordTimer, .reads = {AfterArrowAssist}});
    r.Add(&enemyreaction::TableRow(), {.stage = kSwordTimer, .reads = {AfterArrowAssist}});
    r.Add(&blockhit::TableRow(), {.stage = kSwordTimer,
                                  .body = kGadgets,
                                  .reads = {AfterBlockEffects, AfterHaptics, AfterHorde, AfterFirstPersonCameras,
                                            AfterTantoImpale, AfterArrowDeflect}});
    r.Add(&arrows::TableRow(), {.stage = kSwordTimer, .reads = {AfterInfiniteArrows}});
    // enemydefend before fakeattack: plan_probe.txt's hook takes the start of the same
    // function; fakeattack before the hit log: its probes patch the start of +0xB164A0, which
    // fakeattack checks.
    r.Add(&fakeattack::TableRow(), {.after = {"enemydefend"}, .stage = kSwordTimer, .reads = {AfterReactions}});
    r.Add(&hitlog::TableRow(), {.after = {"fakeattack"}, .stage = kSwordTimer, .reads = {AfterArrowDeflect}});
    r.Add(&standoff::TableRow(), {.stage = kSwordTimer, .reads = {AfterFakeAttack}});
    r.Add(&attackers::TableRow(), {.stage = kSwordTimer, .reads = {AfterMushinLock}});
    // The body block after the gaze (P5): the horde, then the Legends enemies (installed at
    // the gadget counts, above; nothing else of theirs runs in table order).
    r.Add(&enemies::TableRow(), {.stage = kSwordTimer, .body = kGaze, .reads = {AfterMushinLock}});
    r.Add(&legends::TableRow(), {.after = {"enemies"}, .stage = kGadgetCounts, .body = kGaze, .reads = {AfterIai}});
    r.Add(&ghostclones::TableRow(), {.stage = kSwordTimer});
    r.Add(&jutsu::TableRow(), {.stage = kSwordTimer});
    r.Add(&sneak::TableRow(), {.stage = kSwordTimer});
    r.Add(&systemicdump::TableRow());
    r.Add(&jinbuffs::TableRow());
    // The big jump, the double jump and no fall damage (jump.txt, BigJump.h): its hooks go in
    // when its file is first read on.
    r.Add(&bigjump::TableRow());
    // The war table (0.2d): reads the territory book, hands its buffs to jinbuffs (next read).
    r.Add(&wartable::TableRow());
    // The VR inventory (inventory.txt, GameInventory.h): the game's inventory read for the in-game
    // menu's Equipment page, the page's actions on the mod's gear, the game's Gear tab sent to it.
    r.Add(&gameinv::TableRow());
    // The story: the probe, the stamp, then what the stamp drives (tutorials, Jin's place).
    r.Add(&storyprobe::TableRow());
    r.Add(&storystamp::TableRow(), {{"storyprobe"}});
    r.Add(&tutorials::TableRow(), {{"storystamp"}});
    r.Add(&placejin::TableRow(), {{"storystamp"}});
    // The vengeful spirit (spirit.txt, SpiritGame.h): gated on the spirit start (the stamp's), the
    // Legends spawn smoke (Chi-Homura's psys, smokeatpoint's bomb), final death, hard mode.
    r.Add(&spirit::TableRow(), {.after = {"storystamp", "chihomura", "smokeatpoint"},
                                .stage = kSwordTimer,
                                .body = kGaze});
    r.Add(&gamesound::TableRow());
    r.Add(&combatfxprobe::TableRow());
    // A new item without a stop (item_banner.txt, ItemBanner.h): its switch only; prompt stop,
    // the game menu's cards and the HUD's card ask it.
    r.Add(&itembanner::TableRow());
    // The attack lunge (Lunge.h): lunge.txt only; realhit asks, roommove pushes.
    r.Add(&attacklunge::TableRow());
    // Jin's appearance (Appearance.h, docs/JIN-APPEARANCE.md): appearance.txt's read-only probe.
    r.Add(&appearance::TableRow());
    // The samurai creator, its page "Samurai" (creator.txt, SamuraiCreator.h): its page in the in-game VR menu, the
    // look's groups on the hero each image, the class sounds; the preview is asked by the camera.
    r.Add(&creator::TableRow());
    // "Create your samurai" at the spirit start (spirit_creator.txt, SpiritCreator.h): the Samurai page
    // opened once the spirit start is done, its Rise; the spirit's wake waits for it. Not shipped.
    // Its stage B (DeadSamuraiGame.h): Jin's feet and the gaze for the dead samurai's place, after the gaze.
    r.Add(&spiritcreator::TableRow(), {.body = kGaze});
    // Heat and the relief director (reinforce.txt, Reinforce.h, docs/MACRO-LOOP.md 3): after the
    // territory book's loop and the fortress reactions, whose places, levels and moves it reads.
    // Not shipped until its headset pass.
    r.Add(&reinforce::TableRow(), {{"liberation", "fortress_react"}});
    // The village table (villages.txt, Villages.h, docs/VILLAGES.md): read at the start and again when
    // the file changes (every 2 s on this thread), logged; the economy reads it.
    r.Add(&villages::TableRow());
    // The village editor's capture (villages_capture.txt, a developer switch, VillagesCapture.h): the map's
    // villages, fortresses and vendors, and the spots logged in the headset. After the territory book's
    // row, whose ids and areas it uses.
    r.Add(&villagescapture::TableRow(), {{"liberation"}});
    // The macro loop's two probes (docs/MACRO-PROBES.md): nothing without their word. The craft bank
    // (CraftBank.h: economy.txt `probe`), and a friendly person (FollowerProbe.h: followers_probe.txt),
    // after overrun and the zones, which let its friendly group through.
    r.Add(&craftbank::TableRow());
    r.Add(&followerprobe::TableRow(), {{"overrun", "spawnzones"}});
    // corpse_probe.txt (CorpseProbe.h, docs/CORPSE-LIFETIME.md): what takes a dead person away. Reads
    // only; its notice of the end comes from DebugTools' hook, not one of its own.
    r.Add(&corpseprobe::TableRow());
    // The campaign's chapter, then the economy (CampaignGame.h, EconomyGame.h, docs/MACRO-LOOP.md 5): after
    // the book's loop, whose loads, moves and falls they follow, and the raids', whose holds pay. Their
    // lines stand on the War page in this order.
    r.Add(&campaign::TableRow(), {{"liberation"}});
    r.Add(&economy::TableRow(), {{"raids", "liberation", "villages"}});
    // The hired followers (followers.txt, Followers.h, docs/FOLLOWERS.md): after the book and the economy,
    // whose loads and Food they go by, the probe they wait for, and overrun and the zones, which let their
    // friendly groups through.
    r.Add(&followers::TableRow(), {{"economy", "followerprobe", "overrun", "spawnzones", "liberation"}});
    // The XR thread (HeadTracking.cpp's frame, P6): the seamless boot's stages, then the mod's
    // fade (asked only when the boot's black does not already cover the view), then, after
    // xrEndFrame, the debug panel. Installed from xr::Start, before the XR thread; no other hook.
    r.Add(&seamless::XrRow(), {.stage = kXrThread, .xr = kViews});
    r.Add(&fade::TableRow(), {.after = {"seamlessxr"}, .stage = kXrThread, .xr = kViews});
    r.Add(&xr::debugpanellayer::TableRow(), {.stage = kXrThread, .xr = kEndFrame});
}

}  // namespace

Registry& Table() {
    static Registry table;
    static const bool built = (Build(table), true);
    (void)built;
    return table;
}

}  // namespace tsv::feature
