#pragma once

#include "game/Damage.h"
#include "game/DodgeCounter.h"
#include "game/TantoImpale.h"
#include "game/GameMove.h"
#include "game/JinState.h"
#include "game/KatanaFinish.h"
#include "game/ParryKick.h"

// Real swings of the drawn katana hit enemies, through the game's own damage system. It
// works out the damage, the block and the reaction. See "Real hits" in RE-NOTES.md.

#include <cstdint>
#include <string>

#include "game/Scabbard.h"
#include "game/ShieldBash.h"
#include "game/Swing.h"
#include "game/Tanto.h"
#include "game/Unarmed.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature
namespace tsv::foreignweapon {
struct Shares;  // ForeignWeapon.h: a pole's share of the katana's hit at each swing point
}  // namespace tsv::foreignweapon

namespace tsv::realhit {

// base: the game's image. If any of the game's code is not as expected, nothing is ever hit.
void Install(uintptr_t base);
void Remove();
void SetOn(bool on);
// real_hits.txt's word block_cooldown (BlockCooldown.h): for `ms` after a guard of the player's
// stops an enemy's attack (blockhit::NoteAttackStopped), the player's weapons hit nobody: the
// stroke that touches someone then is held ("hit held:"), and the held hits are counted every
// 10 s ("block cooldown:"). 0 for none. Logs a change.
void SetBlockCooldown(uint32_t ms);
// Shields and enemies' drawn weapons stop the blade (EnemyGuard.h); `text` enemy_guards.txt's
// (`cut <power>`: the swing that cuts through a guard, EnemyGuard.h Parse).
void SetGuards(bool on, const std::string& text);
// guard_break.txt: a swing that an enemy's shield or weapon stops wears his block points
// down through the game's own hit, with no health damage (Broken.h), until his guard breaks.
void SetGuardBreak(bool on);
// guard_stagger.txt (GuardStagger.h, docs/BRUTE-STAGGER.md): every meant blade hit wears the
// enemy's guard, he reacts to it, and a broken guard is open for a while; a raised shield is not
// cut through. Without the file: guard_break.txt's rules.
void SetGuardStagger(bool exists, const std::string& text);
// finishers.txt: a swing that would kill presses X instead, for the game's finisher.
void SetFinishers(bool on);
// Its words: the two-hand finishers (KatanaFinish.h), read live. Logs a change.
void SetTwoHand(const katanafinish::Settings& s);
// dodge_counter.txt (DodgeCounter.h): after a perfect dodge, a swing at an enemy out of reach
// asks the dash strike. Logs a change.
void SetDodgeCounter(const dodgecounter::Config& config);
// tanto_impale.txt (TantoImpale.h): after a tanto perfect parry, a real swing at an enemy within
// reach asks the dive (the perfect dodge's dash strike); `probe` logs only.
void SetTantoImpale(const tantoimpale::Config& config);
// The tanto impale's move runs (its dive, or the X after it): the tanto stays in the hand.
bool TantoImpaleRunning();
// The lethal tanto (Backstab.h): which hands hold the blades, each image (CameraProbe's tanto
// update), for the assassination trigger and to put them back after the game's assassination.
void SetTantoHold(const backstab::Hold& hold);
// The game's assassination asked by the tanto's trigger runs: the blades stay in the hands.
bool TantoAssassinationRunning();
// Once, after that move ended: the hold from before it (true), to put back.
bool TakeTantoAssassinationEnd(backstab::Hold* before);
// The newest weapon Jin attacked with (his katana, as a rule), or 0. Any thread.
uintptr_t JinWeapon();
// The game's moves play freely (the default; finisher_old_feel.txt turns it off): the
// mod leaves all of Jin's body to the game's animation, eases in and out of it, pulls the
// two together only until it lands, and hands back when Jin's action changes after it
// (GameMove.h SetEndByAction), not at a fixed time.
void SetMoveFeel(bool free);
bool MovesFree();
// damage_by_hit.txt: a real hit's damage by how hard and where it lands (Damage.h).
void SetDamageByHit(bool on);
// no_heavy_swing.txt turns heavy swings off (HeavySwing.h): every swing is the light attack.
void SetHeavySwings(bool on);
// animal_hits.txt: real swings hit animals too (deer, boars, bears, wolves, dogs, foxes,
// horses that are not Jin's, ...), by how hard they land (AnimalKind.h). Off: the blade
// leaves them alone, as it leaves Jin's own horse always.
void SetAnimals(bool on);
// prop_hits.txt: a real swing that meets a breakable prop (crates, pots, lanterns, ...:
// PropKind.h) sends it the game's own hit, as for an enemy, so that the game breaks it. The
// drawn blade then also cuts through breakables instead of stopping at them (BladeTouch).
void SetProps(bool on);
bool PropsOn();
// hit_tag.txt: one more tag (a hash) on every hit of the player's; 0 none. An experiment.
void SetExtraTag(uint64_t tag);
// guard_react.txt with 0: a strong two-hand swing a guard stops is no hit either (default:
// a blocked hit, which staggers him).
void SetGuardReact(bool on);
// hit_kind.txt: the move kind written at request +0x10 for the player's hits; -1 leaves it.
void SetHitKind(int kind);
// aim_target.txt: a VR swing puts the nearest enemy Jin fought into his attack target
// ([Jin+0x9C8]+0x530), as X does (bout 45), so the enemy sees the attack coming.
void SetAimTarget(bool on);
// An enemy Jin hit or was hit by (any thread).
void NoteFoe(uintptr_t foe);
// The player's head heading in the world (radians), for the cone of aim_target.txt.
void SetGaze(float heading);
// Any thread: that heading, if it was set in the last 0.5 s (a standoff's start, Standoff.h).
bool Gaze(float* heading);
// pair_react.txt: the reactions enemies play against real X attacks (blocks, parries) are
// captured per enemy class, and a VR swing plays the class's reaction on the enemies in the
// cone; a hit on an enemy who is reacting to Jin is stamped Blocked, as the game does.
void SetPairReact(bool on);
// +0xB1EE70 SetPairState(comp, 0, info) was called (game thread).
void OnPairStart(uintptr_t comp, uintptr_t info);
// react_solo.txt: each enemy class's own reaction abilities (what his melee AI fires,
// +0xA7B0D0) are logged and kept per class; a VR swing fires the class's last one on the
// enemies in the cone (+0x873320), and hits on them for 1.2 s are stamped Blocked.
void SetSoloReact(bool on);
// react_browse.txt: each VR swing makes the nearest enemy in the cone play the next ability
// of his own weapon (its rows: [gadget+0x28]+0x350, 0xE0 each, count +0x358), and logs it,
// to find each class's guard, parry and guard stagger.
void SetBrowse(bool on);
// The last real hits that landed, newest first, up to `most` (at most 16). For what comes
// after a hit, such as dismemberment.
int LastHits(damage::Landed* out, int most);
// Whether such a finisher runs now (from the press until just after the enemy is dead), or
// a standoff's strike (Standoff.h).
bool Finishing();
// The game's thread: a move of the game's has `person` now (a finisher of the samurai's, any pair).
bool InGameMoveNow(uintptr_t person);
// His rank (EliteBoss.h): 0 normal, 1 elite, 2 boss. The game's thread.
int RankNow(uintptr_t person);
// The game's thread (shield_stop.txt, ShieldStop.h): whether the shield `bearer` carries stops the
// blade now: not in slow motion, in Mushin or Kanashibari, or in a pair; while his guard is broken or
// knocked away only with `broken`.
bool ShieldStands(uintptr_t bearer, bool broken);
// The camera update only (DirectBlock.h, migration step 5): the game's guard asked of Jin's
// katana by its learned key (reason 123, then 117), in place of LB. True if the game took it.
struct GuardAsk {
    uint64_t key = 0;          // the key the game took, 0 none
    int reason = 0;            // with this reason
    uintptr_t thing = 0;       // Jin's katana, 0 not found
    uint64_t current = 0;      // its move as it was asked
    bool asked = false;        // an ask was made
    const char* why = nullptr;  // why it could not be asked, or null
};
bool AskGuard(GuardAsk* out);
// Any thread: Mushin's strike is not over: its game move (the dive or X) still has Jin's body,
// or its late hit is still to come. The chain re-arms only after (Mushin.h FocusInput).
bool MushinStrikeBusy();
// Iai's empty flash (a fast draw with no enemy to dash to): a glint off the blade's tip. Any
// thread.
void EmptyFlash();
// Any thread: Mushin's strike has Jin's body now (the dive or X): the game's animation takes his
// arms at once (NativeFinisher.h SetQuickLetGo), as a pair of ours does.
bool MushinStrikeHolds();
// Any thread: a person on foot, alive and up (life state 0, health above 0), not an ally: a
// target for Mushin's next strike (never a dead or dying one, bout 212).
bool StrikableNow(uintptr_t target);
// The game's thread (HitLog.cpp, the damage step): a hit by Jin on `target`, with the request's
// flags; the game's own (GameMove.h GameOwnHit) is its move landing.
void NoteGameHit(uintptr_t target, uint32_t flags);

// Ghost Host (GhostHost.h), the hand signs' first spell. ghost_host.txt's words (CameraProbe
// reads it); the cast (any thread: the camera update starts it); a hit with damage on Jin
// (HitLog's damage hook: it drains Resolve while the spell is up).
void SetGhostHost(bool exists, const std::string& text);
void CastGhostHost(float power = 1.0f);  // power: Jutsu.h PowerOf (more ghosts)
// Any thread: Ghost Host is up now (a cast then turns it off: the toggle, 2026-12-11).
bool GhostHostUp();
// Hachiman's Fury (Hachiman.h) from a hand sign (any thread): the camera update plans the chain;
// `spend`: `resolve` Resolve is taken when it begins (nothing, and the cooldown refunded, if no
// enemy is in reach or Jin is busy).
void CastHachiman(bool spend, float resolve, float power = 1.0f);  // power: more cuts
// Genjutsu (GenjutsuGame.cpp), any thread: Jin's stab on `target` from behind after the swap. The
// camera update asks the game's stealth kill at him, else makes the mod's own killing hit, and
// answers by genjutsu::Struck.
void GenjutsuStrike(uintptr_t target);
// A jutsu's strike (Ikazuchi's bolt, game/Ikazuchi.h), the camera update only (Ikazuchi's game step
// runs in it): the game's own hit request on `target` (found as the Iai Flash's cut is: a fan of rays,
// else his own collision part), through his guard, for `strikes` of his hits-to-kill floor
// (HitsToKill.h: his most health / N by his class), else of the lent weapon's amount when the floor
// is not known. His reaction and death are the game's; a kill gives Ki. `why` a literal for the log.
// True when the hit was made; `out` says what it did, or why none was made.
struct SpellStrike {
    bool made = false;
    bool killed = false;   // the amount was his health or more
    bool boss = false;     // a boss or duelist (EliteBoss.h Rank::Boss): never stunned
    bool floored = false;  // by his hits-to-kill floor (else the weapon's amount)
    float amount = 0.0f;
    float before = 0.0f;   // his health before it
    const char* how = nullptr;  // which ray found him (IaiCut), a literal
    const char* why = nullptr;  // no hit: why, a literal
};
bool SpellHit(uintptr_t jin, uintptr_t ignore, uintptr_t target, float strikes, const char* why,
              SpellStrike* out);
// Any thread: a boss or a duelist (EliteBoss.h Rank::Boss), by his class now.
bool IsBoss(uintptr_t person);
// The challenge's chain-slash (ChallengeGame.cpp), any thread: a link on `target`: the camera
// update runs Mushin's own dash and hit on him (`sure`: a kill) and answers by challenge::CutOver.
void AskChainDash(uintptr_t target, bool sure);
void NoteJinStruck(float amount);
// The game's thread (HitLog.cpp, SetMoveState state 0): Jin starts a move, key `key`, at
// `target` (0: none): the dive's ask started it.
void NoteJinMoveStart(uint64_t key, uintptr_t target);
// Any thread: the drawn blade's tip speed (cm/s) of the last camera update, or -1 when no
// swing was followed in the last 100 ms (no blade in the hand, or real_hits.txt off).
float TipSpeed();
// The name of the last of the game's moves that ran, such as "finisher" or "counter".
const char* MoveName();
// The enemy of the game's move that runs, if the two float together for it, or 0.
uintptr_t FinishTarget();
// Any thread: the game's move that has Jin's body now (Finishing): its kind and the enemy it
// was started on (0: none known). False when none runs. For the rescue (Rescue.h).
bool CurrentMove(gamemove::Kind* kind, uintptr_t* target);
// The same, lock-free, and only once the move really started (KillMoveConfirmed): the lock
// break's damage step (LockBreak.h). `lock` a number of the move's own (when its X went in),
// never 0 while it runs.
bool MoveNow(gamemove::Kind* kind, uintptr_t* target, uint64_t* lock);
// A kill move asked of the game (its X, or its ask by key) that has not started yet: the lock break
// shields the samurai's health in it too (the owner, 2026-12-18, bout 383: a rescuer's full blow in a
// counter's kill that was still starting took 37.4 to 1.0, then the next one downed him). Lock-free.
bool MoveAskedNow(gamemove::Kind* kind, uintptr_t* target);
// The lock break (LockBreak.h): the game's move that has Jin's body is over for the mod now, as if
// it had ended: his body, arms, guard, blade and the camera go back to the player at once (the
// move's view fades back). Past its kill point (it landed) with the enemy still standing, the
// killing hit follows (the late hit). False when none runs.
struct MoveBreak {
    gamemove::Kind kind = gamemove::Kind::Finisher;
    uintptr_t target = 0;
    bool landed = false;    // the game's blow had landed on him
    uint64_t sinceX = 0;    // ms since its X (or ask)
    float health = 0.0f;    // his, at the break
    int32_t life = -1;      // his life state (GameMove.h kLifeState), -1 unread
    bool lateKill = false;  // his killing hit follows
};
bool BreakMove(MoveBreak* out);
// Any thread: the kill move on `victim` is a perfect parry's or dodge's (CounterFinisher): the samurai
// earned it, so nobody's strike breaks it or hurts until it is over.
bool CounterKillOn(uintptr_t victim);
// Any thread: the game's move that runs really started (LockBreak.h Confirmed): it landed, or its
// enemy is in a pair with Jin. Before that a hit on Jin means it never started (Update hands back
// at once). The rescue's wave and the lock break wait for it.
bool KillMoveConfirmed();
// Any thread: when Jin last started a move (NoteJinMoveStart), GetTickCount64; 0 never.
uint64_t LastJinMoveStartMs();
// Hands Jin to one of the game's own attack moves on `target` (GameMove.h): X is pressed,
// and the game has his body until it lands and plays out, or misses. For a standoff's
// strike, for example.
bool StartGameMove(gamemove::Kind kind, uintptr_t target);

// The pose, any thread: places along the drawn blade, the tip last, in Jin's space and in the
// world (cm). Null when it is not in his hand. `tanto`: it is the tanto (its damage, no game
// moves), else the katana. `foreign` above 0: an enemy's weapon (enemy_weapons.txt take,
// ForeignWeapon.h), that share of the katana's hit and no game moves.
// `shares` (docs/MORE-WEAPONS.md P1, a pole's hit zones): its share at the swing point a hit
// lands with, a cut's or a thrust's, in place of `foreign` (null: `foreign` at every point).
void SetBlade(const float model[swing::kPoints][3], const float world[swing::kPoints][3],
              bool tanto = false, float foreign = 0.0f, const foreignweapon::Shares* shares = nullptr);
// dual_wield.txt (docs/DUAL-WIELD.md): the blade in the other hand, when both hands hold one
// (the first, SetBlade, is the right hand's). It has its own track: its own swing and cuts
// (Meet), and it guards (BlockHit.cpp, with its own swing history); it tells no enemy of its
// swings and never starts one of the game's moves. Null when there is none.
void SetSecondBlade(const float model[swing::kPoints][3], const float world[swing::kPoints][3],
                    bool tanto, float foreign = 0.0f, const foreignweapon::Shares* shares = nullptr);
// Any thread: the drawn blade is in Jin's right hand now (SetBlade had it in the last 100 ms).
bool BladeInHand();
// The katana's first and last blade points in the world (ShowBlade: Z 5 and 85 along the sword),
// when it was fed within 100 ms and is the katana (not the tanto or a foreign weapon).
bool KatanaEnds(float first[3], float last[3]);
// Any thread: the first and last blade points in the world of the katana (`tanto` false) or the
// tanto, in whichever hand holds it (the main track's, else the second's), fed within 100 ms.
bool HeldBladeEnds(bool tanto, float first[3], float last[3]);

// The tanto (Tanto.h, tanto.txt), from the pose, in each image: whether it is in Jin's right
// hand (then SetBlade has its blade, not the katana's), its handle and tip in the world (cm),
// whether the player is crouched, and tanto.txt. Its real hits do `config.damage` of the
// katana's, and never become the game's moves (no finishers). Crouched with it in the hand,
// its tip near an unaware enemy's neck starts the game's assassination (the camera update).
struct TantoFeed {
    bool held = false;
    float handle[3] = {};
    float tip[3] = {};
    bool crouched = false;
    bool airborne = false;  // off the ground and not on the horse (AirAssassin.h)
    tanto::Config config;
};
void SetTanto(const TantoFeed& feed);

// A held scabbard (Scabbard.h, scabbard.txt): the katana's in the left hand, or the tanto's
// sheath. From the pose, in each image: its ends in the world (cm), `from` the end nearer the
// hand. It blocks (BlockHit.cpp, a stand-in for the blade) and hits people with small blunt
// damage, more for a poke along its axis; never a finisher, no cuts.
struct ScabbardFeed {
    bool held = false;
    scabbard::Kind kind = scabbard::Kind::Katana;
    float from[3] = {};
    float to[3] = {};
    scabbard::Config config;
};
void SetScabbard(const ScabbardFeed& feed);
// A shield taken from a dead enemy (ForeignWeapon.h MakeShield, ShieldGuard.h, 2026-12-12): from
// the pose, in each image it is held: the hand that holds it, its guard's segment along its long
// axis in the world (cm) and its radius, and its name for the log. It guards that side in place of
// that forearm (blockhit::ArmGuards `shield`): a block held still, a parry swung into the attack.
//
// 2026-12-16, the shield bash (ShieldBash.h): a shield in a HAND (`held`; a stowed one
// neither guards nor bashes) also bashes with its face and counters with its parry. For that: its frame in the
// world (rows X across its face, Y its inner side, Z its long axis, then its handle), its face in
// its own frame (CollisionLayer.h ShieldFace), Jin's root in the world (the bash's speed is against
// it), its mass (ForeignWeapon.h) and enemy_weapons.txt's words.
struct ShieldFeed {
    int side = -1;
    float from[3] = {};
    float to[3] = {};
    float radius = 0.0f;
    const char* name = "";  // a literal
    bool held = false;
    float frame[16] = {};
    shieldbash::Face face;
    float root[3] = {};
    float mass = 0.0f;
    shieldbash::Config bash;
};
void SetShield(const ShieldFeed& feed);
// 2026-12-18, the shield brace (ShieldBrace.h): the shield held in `side`'s hand now (fed within
// the last 150 ms): its face's middle and outer face in the world, its mass, name and
// enemy_weapons.txt's words. Any thread; false when that hand holds none.
struct HeldShieldNow {
    int side = -1;
    float centre[3] = {};
    float normal[3] = {};
    float mass = 0.0f;
    const char* name = "a shield";  // a literal
    shieldbash::Config bash;
};
bool HeldShield(int side, HeldShieldNow* out);
// The bare hands (Unarmed.h, hand_to_hand.txt, hand-to-hand H1 and H2): from the pose, in each
// image, in the world (cm). A closed fist's knuckles punch (through the held scabbard's blunt
// path, with the katana's weapon object, so it works sheathed); each forearm that guards goes to
// BlockHit (blockhit::SetArmGuards).
struct FistFeed {
    unarmed::Config config;
    bool fist[2] = {};              // a hand that may punch (an empty hand), 0 the left
    int tier[2] = {2, 2};           // its closure (PunchAssist.h Tier): 0 open, 1 one button, 2 both
    bool armSprint = false;         // the arm sprint drives his steps: no punches
    float knuckles[2][2][3] = {};   // [side][from the wrist's side, to the fingers']
    bool arm[2] = {};               // the forearm's place is known
    bool guards[2] = {};            // and it guards now (unarmed::ArmInFront)
    uint8_t place[2] = {};          // where it is (unarmed::ArmPlace), for the log
    bool mayParry[2] = {};          // its hand is empty
    float forearm[2][2][3] = {};    // [side][the elbow's end, past the wrist]
    float root[3] = {};             // Jin's root: the fists' and arms' speed is against it
    float forward[3] = {};          // his torso's forward (1 long), in the world
    bool katanaDrawn = false;       // the katana is in a hand
    // The charged punch (Charge.h, hand-to-hand H4): the charge is at MAX, so the right fist's
    // next punch that lands kills a normal enemy (an elite or a boss takes a strong hit) and
    // launches him (Launch.h). `chargeId`: which charge, new at each MAX.
    bool charged = false;
    uint32_t chargeId = 0;
};
void SetFists(const FistFeed& feed);
// parry_kick.txt (ParryKick.h): a perfect arm parry, then an arm swing, kicks the parried
// attacker. The control thread.
void SetParryKick(const parrykick::Settings& settings);
// Any thread: how many charges a punch has spent (one per charge, however many it launched).
// The pose job's charge (CameraProbe.cpp) is spent when this changes.
uint32_t ChargedPunches();
// Any thread: the tanto was in his hand in the last 100 ms.
bool TantoInHand();
// Any thread, lock-free (the game's evaluate hook: Tanto.h JudgeGameAssassination): `posed`,
// the VR pose fed the tanto in the last second (it does in every image while it poses Jin's
// arms); `tanto`, it was in the right hand in the last 100 ms; `blade`, a blade was (the
// katana or the tanto, SetBlade).
struct RightHand {
    bool posed = false;
    bool tanto = false;
    bool blade = false;
};
RightHand RightHandNow();

// The camera update only: the game makes its own hits on that thread. `ignore` is what
// leaves Jin out of rays, as for his hands. `jin` is 0 when he is not the one to show.
// twoHands: for physical blocks, which get the same blade.
void Update(uintptr_t jin, uintptr_t ignore, bool twoHands);
// What leaves Jin out of rays, as the last camera update was given it (the arts' walls and spell
// hits, ArtFlightGame.cpp); 0 before the first. The camera update.
uintptr_t RayIgnore();
// The player crouches for real (the legs' drop): only then can a katana kill on an unaware
// enemy become the game's assassination, so only then is it kept from the game's move.
void SetCrouched(bool crouched);

// Any thread: Jin has no health left. He hits nobody, and lets go of the katana.
bool JinIsDead();
// Downed: no health, his life state 2 (waiting for a revive or death): not dead, but no
// swings, no real hits, and the game has his body and arms (bout 207).
bool JinIsDowned();
// Downed or dead (JinDown.h): he holds no weapon, and the mod guards, parries, counters and
// swings nothing for him.
bool JinIsDown();
// JinState (Jin's health and life state, for the HUD) is declared in game/JinState.h.

// Allies (Sides.h). `attacker`'s attack was on Jin (BlockHit: its hit request, or a hit the
// game blocked), so his side is the enemies'.
void NoteAttackerOfJin(uintptr_t attacker);
// Whether this person is on Jin's side, as the attacks on Jin tell so far (false while that
// is not known). His blade's swings are no attack on Jin, and Jin's blade passes him by.
bool IsAlly(uintptr_t person);
// Whether this person is of the side that attacks Jin (false while that is not known).
bool IsEnemy(uintptr_t person);
// Any thread: the game's side of a person (+0x847D80: 0 no team, 1 or 2, 3 or 4 a hero), -1 if
// it cannot be asked yet; and the side that attacks Jin as learned (1 or 2), 0 while not known.
// For debugtools::AllFoesNear (AllFoes.h).
int SideOfPerson(uintptr_t person);
int HostileSide();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::realhit
