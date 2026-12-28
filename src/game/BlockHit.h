#pragma once

// Physical blocks: when the real blade meets an enemy's attack on Jin, the game is never
// asked for its hit. An attack asks for the same one many times, from a sword's own code
// and from the physics contacts, so this is where both ask. See RE-NOTES.md.

#include <cstdint>

#include "game/BladeBlock.h"
#include "game/DefenseEvents.h"
#include "game/MagneticBlock.h"
#include "game/PerfectSlow.h"
#include "game/PoleParry.h"
#include "game/Swing.h"
#include "render/SparkMath.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::blockhit {

// base: the game's image. If the game's code is not as expected, nothing is ever blocked.
void Install(uintptr_t base);
// The camera update only: tells the game to guard (its block, parry or deflect) for `ms`, as the
// mod's LB did: asked of Jin's katana by its learned key and held by the mod (DirectBlock.h,
// vr_input.txt block_direct), or LB held for `ms` (HoldLeftShoulder) when it is not asked or the
// game says no. `again`: a guard let go and started anew (LB released for `gapMs` then held,
// ReleaseThenHoldLeftShoulder with `keepLonger`). `what`: for the log. True if asked by key.
bool GuardForGame(unsigned ms, bool again, unsigned gapMs, bool keepLonger, const char* what);
void Remove();
void SetOn(bool on);
bool On();  // it is on, and ready: the game's own block can be left out
// physical_blocks.txt's words (ParriesOnly.h): parries only (the default), or plain blocks back
// with the word guard. Under parries only a blade, held guard or forearm held still or slow in
// an attack's path blocks nothing (the hit lands), and LB goes to the game only for a parry;
// with hold_blocks (MagneticBlock.h, the default) a blade the magnet says is in the attack's path
// blocks, met by the mod, with its chip. Any thread.
void SetParriesOnly(bool only);
bool ParriesOnly();
// physical_blocks.txt's magnet words (MagneticBlock.h): magnet_radius, magnet_strength, push_cm,
// hold_blocks, chip. Read live; any thread. Logs them when they change.
void SetMagnet(const magblock::Settings& settings);
magblock::Settings Magnet();
// Physical blocks on, and the magnet pulls or pushes the drawn blade (strength or push above 0).
bool MagnetOn();
// The pose job: where the magnet pulls the drawn blade in the first hand now (cm, in the world,
// MagneticBlock.h PullToward), fresh from the camera update. False when it pulls nowhere.
bool MagnetTarget(float out[3]);
// The pose job: the pull it shows now (cm), for the contact's log line.
void NotePulled(float cm);

// The camera update only, which is on the thread of the game's hits. `hilt` and `tip` are the
// drawn blade's ends in the world (cm), or null. `jin` is 0 when he is not the one to show.
void Update(uintptr_t jin, const float* hilt, const float* tip, bool twoHands);
// The camera update only, before Update: a held scabbard or sheath (Scabbard.h, scabbard.txt),
// its ends in the world (cm), or null. It guards as a stand-in for the blade: alone when no
// blade is in the hand, else against each weapon whichever of the two is nearer it.
// `blade`: it is a blade in the other hand (dual_wield.txt, docs/DUAL-WIELD.md), its hilt and
// tip: then the swing that grades a parry it makes (soft, perfect, a block) is its own.
void SetHeldGuard(const float* from, const float* to, bool blade = false);
// The camera update only, before Update: the bare hands' forearms (hand_to_hand.txt, Unarmed.h,
// hand-to-hand H2). Each that guards now meets an attack within the config's reach, as a blade
// of the player's; the nearest of the blade, the held guard and the forearms that met it takes
// it (WeaponCollide.h PickGuard). A forearm parries by its own swing into the attack, and only
// blocks while its hand holds something. LB goes to the game for an arm only with the katana in
// a hand (Unarmed.h ArmMayPressLB): stored, the mod meets the attack. Logged "armguard:".
struct ArmGuards {
    bool on = false;             // hand_to_hand.txt's arm guards (Unarmed.h Guards)
    float reach = 30.0f;         // its numbers (Unarmed.h Config): cm
    float soft = 300.0f;         // cm/s
    float perfect = 600.0f;      // cm/s
    bool known[2] = {};          // the forearm's place is known this image
    bool guards[2] = {};         // and it guards now (Unarmed.h ArmInFront)
    uint8_t place[2] = {};       // where it is (Unarmed.h ArmPlace), for the log
    bool mayParry[2] = {};       // its hand is empty: it may parry
    float from[2][3] = {};       // the elbow's end, in the world (cm)
    float to[2][3] = {};         // 3 cm past the wrist
    float root[3] = {};          // Jin's root: the arm's swing is against it
    bool katanaDrawn = false;    // the katana is in a hand (drawn in the game)
    const char* offWhy = nullptr;  // why `on` is false, for the log (a static string)
    // 2026-12-12 (ShieldGuard.h): a shield held in that hand. Its guard stands in for the
    // forearm's: `from`/`to` are then the shield's long axis, met within `shieldReach` (its half
    // width), and held still it blocks even under parries only. Logged "shield:".
    bool shield[2] = {};
    float shieldReach[2] = {};
    const char* shieldName[2] = {"", ""};  // literals
};
void SetArmGuards(const ArmGuards& arms);
// 2026-12-18, the shield brace (ShieldBrace.h): how far the hand holding a shield is knocked back
// now by an enemy's bash it braced (cm, the world's), springing back. Any thread (the pose's); false
// (and zeros) when it is not.
bool ShieldShove(int side, float out[3]);
// Any thread (dual_wield.txt, DualWield.h): whether the first blade (the one Update is given)
// and the second (a blade in the other hand, SetHeldGuard's) are held in REVERSE. A reverse
// blade lies along the forearm and is swept round the elbow, so whether it swings INTO an
// attack is by how it moves where it meets it (BladeBlock.h MotionAt), not by its tip round
// its hilt; its parries are graded as a forward blade's otherwise. Logged "(reverse grip)".
void SetGrips(bool firstReverse, bool secondReverse);

// What stopped the blade.
enum class Source : uint8_t {
    Met,        // the mod met an attack on Jin (the game never got its hit)
    GameParry,  // the game's own guard, from LB (game_parry.txt), as the attack lands
    GameBlock,  // the game blocked a hit on Jin (flags 03800000, no damage)
    Guarded,    // an enemy's weapon or shield stopped the player's swing (EnemyGuard.h)
};
const char* Name(Source source);

// The last attack that was met. Any thread.
struct Met {
    uint32_t number = 0;  // from 1, and a new one for each
    blade::Guard guard = blade::Guard::None;
    bool twoHands = false;
    float at[3] = {};    // in the world (cm)
    float move[3] = {};  // how the enemy's blade moved there (cm/s), or 0
    float away[3] = {};  // from the attacker to Jin, if `move` is not known, or 0
    int32_t type = -1;   // the game's type of what met the blade (EnemyGuard.h), or -1
    float length = 0.0f;  // cm, or 0
    Source source = Source::Met;
    // How good the guard was, for the clash in the controllers (xr/Haptics.h GuardFeel),
    // below 0 when not known: degrees from a right angle to the attack, where on the blade
    // (0 its hilt, 1 its tip), and the blade's swing into it (cm/s).
    float off = -1.0f;
    float along = -1.0f;
    float swing = -1.0f;
    // The forearm that met it (hand_to_hand.txt): 0 the left, 1 the right; -1 a blade or a held
    // guard. No blade is pushed back for an arm's guard.
    int arm = -1;
    uintptr_t owner = 0;  // the attacker (MetBy), 0 when not known
    // Set by Show (MagneticBlock.h): the push on the drawn hand and blade (cm, 0: Recoil.h's own
    // plan), the magnet's pull shown at the contact (cm), and whether it makes sparks.
    float push = 0.0f;
    float pull = 0.0f;
    bool sparks = false;
    bool shield = false;  // set by Show: `arm` held a shield: wood met it, not steel
};
// `age` is in seconds. False if there was none.
bool Last(Met* met, float* age);

// The last PERFECT arm parry (hand_to_hand.txt), on either path: the mod met it (the katana
// stored), or LB went to the game's guard (the katana in a hand). For the parry kick
// (ParryKick.h, parry_kick.txt). Any thread; false if there was none.
struct ArmPerfect {
    uint32_t number = 0;     // from 1, a new one for each
    uintptr_t owner = 0;     // the attacker
    int arm = -1;            // 0 the left forearm, 1 the right
    unsigned long long tick = 0;  // GetTickCount64
    bool byMod = true;       // false: LB for the game's guard
    float swing = 0.0f;      // the arm's swing into it, cm/s
};
bool LastArmPerfect(ArmPerfect* out);

// The last PARRY of an attack by a held shield (ShieldGuard.h) that the mod met: swung into it,
// soft or perfect (a block held still is none; the game's guard, LB with the katana in a hand,
// plays its own reaction). For the shield's counter (ShieldBash.h, RealHit.cpp ShieldCounter: the
// attacker recoils). Any thread; false if there was none.
struct ShieldParry {
    uint32_t number = 0;          // from 1, a new one for each
    uintptr_t owner = 0;          // the attacker
    int arm = -1;                 // the hand that holds the shield: 0 the left, 1 the right
    blade::Guard guard = blade::Guard::None;
    unsigned long long tick = 0;  // GetTickCount64
    float swing = 0.0f;           // the shield's swing into it, cm/s
    const char* name = "";        // the shield's (a literal)
};
bool LastShieldParry(ShieldParry* out);

// Shows something that stopped the blade: sparks (not for the game's own guards, which
// have theirs), a push (Recoil.h) and a clash in the controllers. `number` is set here.
void Show(const Met& met);

// recoil.txt: the push is by the weapon, its speed and the guard, and moves the hand too
// (Recoil.h Plan). `strength` and `settle` are its numbers, made valid here.
void SetRecoil(bool on, float strength, float settle);
bool RecoilOn(float* strength = nullptr, float* settle = nullptr);  // false when off

// Any thread (the game's damage function): a hit on Jin by `attacker` that the game
// blocked. For recoil.txt, picked up by the camera update.
void BlockedOnJin(uintptr_t attacker);

// The attack cooldown after a block (BlockCooldown.h, real_hits.txt block_cooldown). Any thread:
// a guard of the player's stopped an enemy's attack now: the mod met it (a blade, a held guard,
// a forearm, a shield: Show with Source::Met), the game's guard landed (Source::GameParry), the
// game blocked a hit on Jin (HitLog.cpp), or the game's perfect parry opened its slow motion.
// `what`: a literal, for the log; `attacker` 0 when not known.
void NoteAttackStopped(const char* what, uintptr_t attacker);
struct Stopped {
    uint64_t tick = 0;       // GetTickCount64, 0: none yet
    const char* what = "";   // a literal
    uintptr_t attacker = 0;  // 0 when not known
};
Stopped LastStopped();

// The camera update only: the blade is meeting this person's attack, or just did, so it
// does not hit them.
bool Clashes(uintptr_t person);

// game_parry.txt: when the blade is set to meet an enemy's attack, press LB on the virtual
// pad, and let the game make its own block, soft parry or perfect parry, with the enemy's
// reaction. A hit that comes before the press is still met as before.
void SetGameParry(bool on);
bool GameParry();

// How long before the blades meet LB goes down for a perfect parry, a soft parry and a block
// (seconds, 0 to 1). parry_timing.txt.
void SetParryLeads(float perfect, float soft, float block);

// Whether Jin guarded in the last kGuardingMs (Swing.h GuardingFoes: the mod's soft or
// perfect parry, an attack the blade met, or the window of an attack LB was pressed for
// opening), and whom against, when the blade meets `target`: his blade does not hit that
// one then, so a parry does not also cut the enemy down; another enemy only by a clearly
// meant cut (Swing.h MayHitWhileGuarding). Any thread.
swing::Guarding GuardingFor(uintptr_t target);

// Whether LB going down at `press` was only the mod's presses for plain blocks (Swing.h
// GuardFoes::OnlyBlocks): then it is no guard of the player's for a hit's Meant. Any thread.
bool PressWasOnlyBlocks(unsigned long long press);

// game_parry.txt: whom LB going down at `press` (input::LastGuardPress) was for, when the
// blade meets `target` (Swing.h GuardFoes): the attacks the mod pressed it for. Unknown when
// the mod did not put it down (the player's own LB, or LB for an arrow). `foe`, if not null:
// the attacker it was for, or 0. Any thread.
swing::GuardFor GuardWasFor(uintptr_t target, unsigned long long press,
                            uintptr_t* foe = nullptr);

// The game's own slow motion after a perfect parry or a perfect dodge (SlowMotion.h): a
// swing then is the game's counter or dash strike (RealHit.h); once.
bool CounterWindow();
void CounterUsed();
// The counter connected: the perfect's slow motion over at once, the game's own too (a finisher
// plays in real time). The camera update.
void EndPerfect(const char* why);
// The game's slow motion, for any reason: enemies do not guard then.
bool SlowMotion();
// Any thread: the game's time scale now (SlowMotion.h), read afresh; NAN if it can not be.
// 0 in a pause menu, and in a tutorial's prompt that waits for a button (FreezePrompt.h).
float GameTimeScale();
// Whether the open counter window came after a dodge (B): the game's dash strike.
bool CounterIsDodge();

// The slow motion after a perfect parry or dodge (PerfectSlow.h, dodge_counter.txt
// `perfect_slow`): the game's own or the mod's, one of them. With it on, CounterWindow is open
// through it until the counter (CounterUsed), and the counter is the player's own blade (RealHit
// Meet), never the game's X.
void SetPerfectSlow(const perfectslow::Settings& settings);
struct PerfectNow {
    uint32_t number = 0;     // from 1, a new one for each perfect
    bool on = false;         // the world is slowed for it now
    bool byMod = false;      // by the mod (else the game's own)
    bool dodge = false;
    bool counter = false;    // its counter has not landed yet
    uintptr_t attacker = 0;  // 0 when not known (a dodge, the game's own)
    uint64_t since = 0;      // ms since the parry's sparks (or the press)
    bool shield = false;     // a held shield parried it (its own recoil: ShieldBash.h)
};
// Any thread. Off (not `on`) with the feature off.
PerfectNow Perfect();
// Any thread: the game graded a dodge of the player's perfect (DodgeWindowGame.cpp); `time` the
// dodge's own, in the game's clock: the same dodge is asked about many times.
void NoteDodgePerfect(int time);

// Any thread (RealHit SetBlade, SetSecondBlade): the weapon in the main hand and in the other
// (DefenseEvents.h): its row of the defense rules grades its parries (the katana's row is the
// old grading), and the events it publishes name it.
void SetHandWeapon(bool second, defense::Weapon weapon);
defense::Weapon MainWeapon();

// The swing speeds (cm/s) for a soft and a perfect parry. parry_swing.txt.
void SetParrySwing(float soft, float perfect);

// How a pole's thrust is parried (PoleParry.h). pole_parry.txt.
void SetPoleParry(const blade::PoleParry& pole);

// The game thread: a weapon of `owner`'s has its hit window open now: his blade is on its way through.
bool Striking(uintptr_t owner);
// Any thread: a weapon's hit window opened or closed (+0x87C470), enemies' too.
void WindowChanged(uintptr_t weapon, bool open);
// Any thread: the game began to grade `weapon`'s attack on Jin (DodgeWindowGame.cpp): the
// weapon is followed from then on, before its hit window or its hit (a red thrust's window may
// never come).
void NoteAttackComing(uintptr_t weapon);

// Any thread: the drawn sword left Jin's hand (`why` must stay valid: a literal). Within
// 1 s of a guard, the camera update logs a "parry slip:" line.
void NoteSwordLeft(const char* why);
// sparks.txt: sparks wherever the blade meets something solid (ContactSparks.h), without a
// push or a clash: the world, where the drawn sword stops (physical_sword.txt), and the
// armour of people it cuts.
void SetContactSparks(bool on);
bool ContactSparks();
// sparks.txt's words (render/SparkLook.h): how all of the mod's sparks look, the block's and
// the contact ones. Read live; any thread. Logs the look when it changes.
void SetSparksLook(const sparks::Look& look);
sparks::Look SparksLook();
// Any thread. What the blade met, with the game's surface type (-1 if not known), for the
// log; `burst` is the sparks made there, or null for none. `person`: a part of somebody.
void Contact(const sparks::Burst* burst, int surface, bool person);
// The newest two bursts of Contact, newest first, and their ages (s). Returns how many.
int ContactBursts(sparks::Burst out[2], float age[2]);
// The camera update: once a second, logs what the blade met and the sparks that it made.
void LogSparks();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::blockhit
