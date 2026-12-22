#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// fake_attack.txt: a VR swing looks to enemies like a real attack of Jin's, without Jin
// running a game move (the owner, 2026-12-02: "use what we have, we just need all the
// hooks"). A real entry goes into each foe's own ring of incoming attacks (+0xB164A0, closed
// by +0xB0C1B0), and five game functions are hooked for Jin only, while a fake attack lasts:
//   +0xB20D00 PredictImpactTime(Jin's comp)   -> the predicted contact tick
//   +0xB11FA0 FindSoonestIncomingAttack(foe)  -> our ring entry, if sooner
//   +0x873810 attack id of Jin's katana        -> a fresh id per swing
//   +0x872270 ability match of Jin's katana    -> as if the chosen ability row were current
//   +0x872350 target check of Jin's katana     -> true
// Jin's comp and katana are never written. RE-NOTES.md "Faking Jin's attack".
namespace tsv::fakeattack {

// Installs the hooks only if `wanted` (fake_attack.txt or plan_probe.txt there at start): they
// are experiments, and a player without them gets the game's functions untouched.
void Install(uintptr_t base, bool wanted);
void Remove();
void SetOn(bool on);
bool On();
// plan_probe.txt: log only. Every plan the game evaluates for Jin (+0xB0EDD0: his X, his Y,
// any ability), with its arguments and the rows it plans, to copy them in a fake attack.
void SetProbe(bool on);
// fake_guard.txt (with fake_attack.txt): phase 2, the foe's paired reaction. The game decides
// how a foe meets Jin's attack when it describes the move (+0xB18610 -> +0x87AF60, the outcome
// object: 0 Damage, 9 Blocked, 10 Reversed ...), and only a Blocked/Reversed outcome gives the
// move a partner half (the foe's guard or parry) and a row for the foe that SetPairState
// starts. Bout 64: our evaluations got 0 (Damage), so no partner and no row. With this on, a
// Damage/Stun/Miss outcome of our own evaluation becomes Blocked (if Jin's ability has a Blocked
// animation), and a Blocked/Reversed outcome is put on the katana (+0x678) as SetMoveState does.
void SetGuard(bool on);
// With fake_guard.txt: 1 if `person`'s animation has the game's guard window open now (the tag
// 0x25BD552CE3D14B that +0x86F0F0 blocks a real X with), 0 if not, -1 if not known or off.
// 2 if it is closed now but was seen open within kGuardMemoryMs (looked at each frame of a
// fake attack); `sinceMs` gets how long ago it was last seen open (~0 if never).
inline constexpr uint64_t kGuardMemoryMs = 300;
int GuardWindow(uintptr_t person, uint64_t* sinceMs = nullptr);
// The same look (1 open, 0 closed, -1 not known) without the memory: a watcher's look must not make
// a guard count as "seen open moments ago" for the blade (CombatStatesGame.cpp).
int PeekGuardWindow(uintptr_t person);

// On the game thread, when the combat arbiter tells enemies of a VR swing (its tip comes toward
// them, CombatArbiter.h): Jin attacks `foes` (up to kMostFoes) with his ability `key` (a row of
// his katana's ability table), meeting them in `seconds`. Only the warning: the ring entries,
// with no outcome, and no pair (bout 93: a pair started there pulled Jin while the player
// swung forward). The key is his light opener, or his heavy attack for a heavy swing
// (HeavySwing.h); `why`, if not null, is said in the log line after the key. Called again for
// the same swing, it ends the first telling and tells them anew (a swing that became heavy).
inline constexpr int kMostFoes = 4;
bool Begin(uintptr_t jin, uintptr_t katana, const uintptr_t* foes, int count, uint64_t key,
           float seconds, const char* why = nullptr);
// fake_guard.txt, on the game thread, while a fake attack lasts: the blade has just met `foe`
// in his open guard window (RealHit.cpp). If the combat arbiter allows a pair
// (arbiter::AskPairStart), the game's evaluator plans Jin's attack at him (his guard window
// open: Blocked) and his paired deflect starts now, at the contact. True if it plays; the
// caller then makes the contact his block, so the animation and the result agree.
bool DeflectAtContact(uintptr_t foe);
// Each frame on the game thread: ends the fake attack once `swinging` is false or it ran long.
void Update(bool swinging);

// fake_events.txt (with fake_attack.txt): when a fake attack ends with the katana still in the
// right hand (arbiter::MayFightWithSword), each foe it met is told, as
// SetMoveState tells the target of a real X (+0xB1F620 -> event 0x99 on +0x4E5580), that Jin's
// move went to state 4 with its outcome; the foe's melee node then runs the game's own response
// to that outcome (+0xA7DD30: his stance, mode, squad), as after a real X. Jin's comp shows the
// state only while the event is handled. RE-NOTES.md "The guard after X".
void SetEvents(bool on);
// What a VR swing of the current fake attack did to `foe`: 0 Damage (the hit landed), 9 Blocked
// (his guard stopped it). Ignored for foes the fake attack is not aimed at.
void NoteContact(uintptr_t foe, int outcome);
// enemy_react.txt (EnemyAIReact.h), the game thread: the swing's outcome on `foe` is decided at the
// blade's contact (his hurt, his dodge, his parry): his ring entry for this swing is closed now, so
// his AI starts no guard of its own for it after the fact (bout 2026-12-18 09:01:16: the hit landed
// and his guard window opened 1 ms later). He is still told the outcome at the end (NoteContact).
void Drop(uintptr_t foe);

// Ending a downed enemy's suffering (bout 79): X is the game's end-suffering only while the
// game offers it (its prompt: X goes to the context gadget, ability 7C81438F87D68CB5);
// otherwise X is a plain attack on the katana, a whiff that took Jin's body three times.
// Until `untilTick`, Jin's plans for X (reasons 0 and 117) that are not the end-suffering
// are refused. EndSufferingResult: 0 nothing yet, 1 the game started it, -1 refused.
void ExpectEndSuffering(uint64_t untilTick);

// The game's own assassinations are the tanto's alone (the owner, bout 219, 2026-12-06; Tanto.h
// JudgeGameAssassination): any plan of Jin's whose ability is a stealth kill (0F2E52D4...) is
// refused in the evaluate hook unless the tanto is in the right hand (realhit::RightHandNow),
// the mod presses for one itself (AllowAssassination, until `untilTick`), or no VR pose feeds
// the hands. The game's dispatcher then gives the press to the katana's own X. The hook is
// installed for this even without fake_attack.txt (Install). Any thread.
void AllowAssassination(uint64_t untilTick);

// The backstab (Backstab.h): until `untilTick`, the game's stealth check (+0x8E8E90) skips its
// awareness test for `target` alone, so the game's assassination asked at him may take an aware
// enemy (its other tests stand). 0 closes it. StealthCheckCounts: whether the hook is in, and
// how often the check ran for him in the window, and said yes. Any thread.
void AllowStealthKill(uintptr_t target, uint64_t untilTick);
struct StealthChecks {
    bool hooked = false;
    uint32_t asked = 0;
    uint32_t yes = 0;
};
StealthChecks StealthCheckCounts();

// Any thread: a paired reaction the mod started (fake_guard.txt) holds Jin now: the foe's pair
// state (+0x10B0) is not -1 and his partner (+0x10B8) is Jin. The game then moves Jin's body in
// the pair (bout 91: a shield block pulled him in, and the player's arms fought it). Who has
// his body then is the combat arbiter's to say (CombatArbiter.h, HeldPair below).
bool PairHoldsJin();
int EndSufferingResult();

// The combat arbiter (CombatArbiter.h), on the game thread: the newest pair of ours that holds
// Jin now (as PairHoldsJin), when it started (GetTickCount64) and its outcome (9 Blocked, 10
// Reversed, ...). False if none does.
struct PairView {
    uintptr_t foe = 0;
    uint64_t startMs = 0;
    int outcome = -1;
};
bool HeldPair(PairView* out);
// The game thread: ends every pair of ours that holds Jin now, as the old ones are ended after
// kPairMs (SetPairState(his comp, -1)), so the game stops pulling Jin. Their slots are kept
// (what each foe met still goes to fake_events.txt). Returns how many were ended.
int EndHeldPairs();
// The game thread: the game's OWN pair on Jin in which he is the defender: an enemy's attack at
// him that the game made a block (9) or a parry (10), whose paired move pulls Jin (bout 95:
// LB's block of a spearman's thrust, 0.4 to 0.55 s). Jin's comp +0x10B0 not -1, its partner
// (+0x10B8) attacking him (move state 0..5, his spec's target Jin) with that outcome on his
// weapon (+0x570, +0x678, +0x28). `startMs` is when Jin's pair began (first seen). Never ended
// by us: the game ends it.
bool GamePairOnJin(PairView* out);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::fakeattack
