#pragma once

// infinite_resolve.txt: Jin's Resolve stays at its maximum, for tests. No game code here, so
// it is tested on its own (tests/infinite_resolve_selftest.cpp); the hook is in
// InfiniteResolveGame.cpp.
//
// [static, build v1053.9.1110.1020; docs/RE-NOTES.md "Jin's Resolve"] The game calls Resolve
// the "ultimate" (its script natives: ULTIMATE_CHARGES_CUR, _MAX, ADJUST_ULTIMATE_CHARGES,
// FILL_ / CLEAR_ULTIMATE_BAR; the hero ability 0x8F is "InfiniteUltimate"). It is a float on
// the hero (Jin, [+0x34DBC30]) at +0x43A4, in Resolve units (one per segment of the meter);
// his most is 3 plus the hero's stat 167 ("SamuraiMeterAmount", the float at +0x4644).
// Every change of it goes through one setter, +0x8FB680(hero, new, reason, flag, delta): the
// spends (the heal, the revive, the Ghost weapons and techniques: the game's scripts through
// ADJUST_ULTIMATE_CHARGES, the adjust +0x8E28E0), the gains (kills, parries, a safe fall) and
// the load. It stores the new value at +0x8FB6AD, then copies it to the save and posts the
// HUD's event (0xF0).
//
// The mod hooks that store: while the switch is on, Jin's new Resolve is never below his
// maximum, so a spend leaves it full and any change fills it. A load or turning the switch on
// changes nothing by itself, so the control thread also tops it up (writes the maximum) when
// it finds it lower. Removed, Resolve is spent again; nothing has to be given back.

#include <cmath>
#include <cstdint>
#include <string>

namespace tsv::infiniteresolve {

// Jin + this: his Resolve now (float).
inline constexpr uint32_t kResolveAt = 0x43A4;
// Jin + this: the hero's stat 167 (the stats are floats at +0x43A8 + 4 * stat), the Resolve he
// has beyond the base; his most is kBase plus it (ULTIMATE_CHARGES_MAX, +0x8EB310).
inline constexpr uint32_t kMoreAt = 0x4644;
inline constexpr float kBase = 3.0f;
inline constexpr uint32_t kBaseConst = 0x13B12B0;  // the 3.0 the game adds (rip-relative)

// The setter's store, `movss [rcx+0x43A4], xmm1`, the hook. There: rcx = rbx = the hero,
// xmm1 = the new Resolve, xmm6 = the old one (read just before), r8 = r14 = the reason (a
// 64-bit hash), r9b = the flag. The bytes are checked from `mov r14, r8` (the setter's
// argument kept) through the store.
inline constexpr uint32_t kSetCheck = 0x8FB69F;
inline constexpr uint32_t kSetHook = 0x8FB6AD;
inline constexpr uint8_t kSetBytes[] = {
    0x4D, 0x8B, 0xF0,                                      // mov r14, r8
    0xF3, 0x0F, 0x10, 0xB1, 0xA4, 0x43, 0x00, 0x00,        // movss xmm6, [rcx+0x43A4]
    0x48, 0x8B, 0xD9,                                      // mov rbx, rcx
    0xF3, 0x0F, 0x11, 0x89, 0xA4, 0x43, 0x00, 0x00};       // movss [rcx+0x43A4], xmm1
// ULTIMATE_CHARGES_MAX's getter, the whole function: `call +0x846CE0; movss xmm0,
// [rbx+0x4644]; addss xmm0, [+0x13B12B0]; ret`. The maximum the mod uses is the same sum.
inline constexpr uint32_t kMaxGetter = 0x8EB310;
inline constexpr uint8_t kMaxBytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0xC2, 0xB9,
    0xF5, 0xFF, 0xF3, 0x0F, 0x10, 0x83, 0x44, 0x46, 0x00, 0x00, 0xF3, 0x0F,
    0x58, 0x05, 0x82, 0x5F, 0xAC, 0x00, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};

// More than this is not Resolve (the meter has a handful of segments).
inline constexpr float kMost = 100.0f;
// The top-up writes only when Resolve is this much under the maximum.
inline constexpr float kSlack = 0.001f;

// The file is the switch; its text is not read.
inline bool Parse(bool exists, const std::string& /*text*/) { return exists; }

inline bool Sane(float v) { return std::isfinite(v) && v >= 0.0f && v <= kMost; }

// Jin's maximum from the stat at kMoreAt; -1 when that is not a sane number.
inline float Max(float more) {
    if (!std::isfinite(more) || more < 0.0f || more > kMost - kBase) {
        return -1.0f;
    }
    return kBase + more;
}

// What the setter stores for `wanted` (it had `was`). Only Jin's, only while on: never under
// his maximum; with no sane maximum, never under what he had (a spend is refused).
inline float Keep(bool on, bool jin, float was, float wanted, float max) {
    if (!on || !jin) {
        return wanted;
    }
    if (max >= 0.0f) {
        return std::isfinite(wanted) && wanted >= max ? wanted : max;
    }
    if (Sane(was) && !(wanted >= was)) {
        return was;
    }
    return wanted;
}

// The control thread's top-up: true when Jin's Resolve `now` should be written to `max`. Never
// over something that is not Resolve (not sane): then the place is wrong, and nothing is written.
inline bool TopUp(bool on, float now, float max) {
    return on && max >= 0.0f && Sane(now) && now < max - kSlack;
}

}  // namespace tsv::infiniteresolve
