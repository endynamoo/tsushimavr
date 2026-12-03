#pragma once

#include <cstdint>

// fake_attack.txt: a VR swing looks to enemies like a real attack of Jin's, without Jin
// running a game move (the owner, 2026-12-02: "use what we have, we just need all the
// hooks"). A real entry goes into each foe's own ring of incoming attacks (+0xB15FB0, closed
// by +0xB0BCC0), and five game functions are hooked for Jin only, while a fake attack lasts:
//   +0xB20810 PredictImpactTime(Jin's comp)   -> the predicted contact tick
//   +0xB11AB0 FindSoonestIncomingAttack(foe)  -> our ring entry, if sooner
//   +0x8733A0 attack id of Jin's katana        -> a fresh id per swing
//   +0x871E00 ability match of Jin's katana    -> as if the chosen ability row were current
//   +0x871EE0 target check of Jin's katana     -> true
// Jin's comp and katana are never written. RE-NOTES.md "Faking Jin's attack".
namespace tsv::fakeattack {

// Installs the hooks only if `wanted` (fake_attack.txt or plan_probe.txt there at start): they
// are experiments, and a player without them gets the game's functions untouched.
void Install(uintptr_t base, bool wanted);
void Remove();
void SetOn(bool on);
bool On();
// plan_probe.txt: log only. Every plan the game evaluates for Jin (+0xB0E8E0: his X, his Y,
// any ability), with its arguments and the rows it plans, to copy them in a fake attack.
void SetProbe(bool on);

// On the game thread, when a VR swing starts: Jin attacks `foes` (up to kMostFoes) with his
// ability `key` (a row of his katana's ability table), meeting them in `seconds`.
inline constexpr int kMostFoes = 4;
bool Begin(uintptr_t jin, uintptr_t katana, const uintptr_t* foes, int count, uint64_t key,
           float seconds);
// Each frame on the game thread: ends the fake attack once `swinging` is false or it ran long.
void Update(bool swinging);

}  // namespace tsv::fakeattack
