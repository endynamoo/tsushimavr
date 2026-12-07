#pragma once

// Every living hostile person near Jin, aware of him or not (docs/STANDOFF-STATUS.md, "The ghost
// standoff"). The pure part, tested in tests/all_foes_selftest.cpp; DebugTools.cpp reads the
// game and asks these.
//
// Why: the census (the directors' waves, Jin's ring of incoming attacks, his target and partner)
// only knows the enemies who fight Jin. In bout 156 (17:15:44) two archers and a brute who had
// not noticed him were in front, and the census had nobody: the standoff's start, Mushin's dash
// and the standoff's dash chain found "0 living of 0 in the roster".
//
// The source: every character the game spawns goes through one function, and every one it
// takes away through another [static, from the exe; both balanced, as the pawn count shows]:
//   +0x6984B0  slot 0x60 of the CStep and CStepSwap vtables (and CHorse's): "add to the world";
//              it is the only place that adds to the pawn count (+0x6984C1, inc [+0x33C9648]).
//   +0x698720  slot 0x130 of the CStep and CStepSwap vtables: "take out of the world"; the only
//              place that takes from the pawn count (+0x69893F, dec [+0x33C9648]).
// The mod hooks both at their first instruction (rcx is the character) and keeps the pointers
// in a fixed set (Registry). Nothing is written to the game. A pointer is believed only while
// its vtable is still CStep's or CStepSwap's (read under SEH), so a freed one is passed over.
//
// Who counts (Judge): a CStep or CStepSwap, not an animal and not a villager (the archetype's
// flags: 0x2 animal, 0x20000 PedMale/PedFemale), not the Hero archetype, alive (health over 0,
// life state 0 or not read), not an ally (RealHit's learned sides, Sides.h), and hostile: in
// the census (he fights Jin), or of the hostile side by the game's +0x847D80. The hostile side
// is RealHit's learned one, else side 2: the enemies were side 2 in both bouts that learned it
// (2026-12-04 16:16:37 and 16:21:16) [live]. Bandits on another team than the Mongols' would be
// side 1 and missed unless they fight Jin [not checked].

#include <atomic>
#include <cmath>
#include <cstdint>

namespace tsv::allfoes {

// The game's, build v1053.9.1110.1020 [static].
inline constexpr uintptr_t kAddToWorld = 0x6984B0;
inline constexpr uintptr_t kTakeFromWorld = 0x698720;
inline constexpr uintptr_t kAddSlot = 0x60;
inline constexpr uintptr_t kTakeSlot = 0x130;
// Their first bytes: push rbx; sub rsp,0xB0; mov rbx,rcx / push rbp; push rsi; sub rsp,0x28.
inline constexpr uint8_t kAddCode[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9};
inline constexpr uint8_t kTakeCode[] = {0x40, 0x55, 0x56, 0x48, 0x83, 0xEC, 0x28};

inline constexpr uint32_t kPedFlag = 0x20000;   // PedMale, PedFemale only (AnimalKind.h's table)
inline constexpr uint32_t kAnimalFlag = 0x2;
inline constexpr int32_t kHeroArchetype = 12;
inline constexpr int kDefaultHostileSide = 2;   // [live] bouts of 2026-12-04, see above
inline constexpr float kDefaultRadius = 2000.0f;  // cm: "within about 20 m"
// A dash goes on the flat: one this far above or below (a tower's archer, a roof) is not a
// target for it (he is still listed).
inline constexpr float kDashHeight = 250.0f;  // cm

// --- The set of characters in the world ----------------------------------------------------
// Fixed size, lock-free: the hooks run on the game's threads, the readers on the mod's.
class Registry {
public:
    static constexpr int kSize = 1024;

    // True if `who` is now in the set (it was, or there was room).
    bool Add(uintptr_t who) {
        if (!who) {
            return false;
        }
        for (const auto& s : slots_) {
            if (s.load(std::memory_order_relaxed) == who) {
                return true;
            }
        }
        for (auto& s : slots_) {
            uintptr_t empty = 0;
            if (s.compare_exchange_strong(empty, who, std::memory_order_relaxed)) {
                count_.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
        }
        full_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    // True if `who` was in the set.
    bool Remove(uintptr_t who) {
        if (!who) {
            return false;
        }
        bool found = false;
        for (auto& s : slots_) {
            uintptr_t was = who;
            if (s.compare_exchange_strong(was, 0, std::memory_order_relaxed)) {
                count_.fetch_sub(1, std::memory_order_relaxed);
                found = true;  // go on: a pointer is never in twice, but be sure
            }
        }
        return found;
    }

    // Up to `most` of them, in no order. Returns how many.
    int Snapshot(uintptr_t* out, int most) const {
        int n = 0;
        for (const auto& s : slots_) {
            if (n >= most) {
                break;
            }
            if (const uintptr_t who = s.load(std::memory_order_relaxed)) {
                out[n++] = who;
            }
        }
        return n;
    }

    // Whether `who` is in the set now.
    bool Has(uintptr_t who) const {
        if (!who) {
            return false;
        }
        for (const auto& s : slots_) {
            if (s.load(std::memory_order_relaxed) == who) {
                return true;
            }
        }
        return false;
    }

    int count() const { return count_.load(std::memory_order_relaxed); }
    int missed() const { return full_.load(std::memory_order_relaxed); }  // no room for them

private:
    std::atomic<uintptr_t> slots_[kSize] = {};
    std::atomic<int> count_{0};
    std::atomic<int> full_{0};
};

// --- Who counts ---------------------------------------------------------------------------

struct Candidate {
    bool person = false;        // a CStep or CStepSwap (vtable read under SEH)
    int32_t archetype = -1;     // -1: not read
    uint32_t archetypeFlags = 0;  // AnimalKind.h's table for it (0 when not known)
    float health = -1.0f;
    int32_t life = -9;          // 0 alive, 2 downed, 3 dead, -9 not read
    bool inRoster = false;      // the census has him: he fights Jin
    bool ally = false;          // RealHit's learned sides say he is on Jin's
    int side = -1;              // the game's +0x847D80, -1 not read
    int hostileSide = 0;        // RealHit's learned one, 0 not known yet
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;  // from Jin's feet, cm
};

enum class Verdict : uint8_t { Foe, NotPerson, Animal, Villager, Hero, Dead, Downed, Ally, NotHostile, Far };

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Foe: return "a foe";
        case Verdict::NotPerson: return "not a person";
        case Verdict::Animal: return "an animal";
        case Verdict::Villager: return "a villager";
        case Verdict::Hero: return "the Hero archetype";
        case Verdict::Dead: return "dead";
        case Verdict::Downed: return "downed";
        case Verdict::Ally: return "an ally";
        case Verdict::NotHostile: return "not of the hostile side";
        case Verdict::Far: return "too far";
    }
    return "?";
}

inline int HostileSide(int learned) { return learned == 1 || learned == 2 ? learned : kDefaultHostileSide; }

inline float Flat(float dx, float dy) { return std::sqrt(dx * dx + dy * dy); }

inline Verdict Judge(const Candidate& c, float radius) {
    if (!c.person) {
        return Verdict::NotPerson;
    }
    if (c.archetypeFlags & kAnimalFlag) {
        return Verdict::Animal;
    }
    if (c.archetypeFlags & kPedFlag) {
        return Verdict::Villager;
    }
    if (c.archetype == kHeroArchetype) {
        return Verdict::Hero;
    }
    if (!(c.health > 0.0f) || c.life == 3) {
        return Verdict::Dead;
    }
    if (c.life == 2) {
        return Verdict::Downed;
    }
    if (c.ally) {
        return Verdict::Ally;
    }
    if (!c.inRoster && c.side != HostileSide(c.hostileSide)) {
        return Verdict::NotHostile;
    }
    const float cm = Flat(c.dx, c.dy);
    if (!std::isfinite(cm) || cm > radius) {
        return Verdict::Far;
    }
    return Verdict::Foe;
}

// --- Jin's allies, from the same list (the horde, IntroHorde.h) --------------------------------
//
// The same side test, the other side: an ally is of side 1 or 2 and not the hostile one
// (RealHit's learned side, else kDefaultHostileSide). The horde counts both sides near Jin
// with them, since the intro's scripted people are in none of its tracked rosters (bout 160).
inline bool AllySide(int side, int learned) {
    return (side == 1 || side == 2) && side != HostileSide(learned);
}

// For an ally (c.ally is ignored: the side decides): Foe means "counts as an ally" here.
inline Verdict JudgeAlly(const Candidate& c, float radius) {
    if (!c.person) return Verdict::NotPerson;
    if (c.archetypeFlags & kAnimalFlag) return Verdict::Animal;
    if (c.archetypeFlags & kPedFlag) return Verdict::Villager;
    if (c.archetype == kHeroArchetype) return Verdict::Hero;
    if (!(c.health > 0.0f) || c.life == 3) return Verdict::Dead;
    if (c.life == 2) return Verdict::Downed;
    if (!AllySide(c.side, c.hostileSide)) return Verdict::NotHostile;  // not of Jin's side
    const float cm = Flat(c.dx, c.dy);
    if (!std::isfinite(cm) || cm > radius) return Verdict::Far;
    return Verdict::Foe;
}

// In front: within `coneCos` of `heading` (radians, atan2(y, x)) on the flat. One standing on
// Jin counts.
inline bool InFront(float dx, float dy, float heading, float coneCos) {
    const float cm = Flat(dx, dy);
    if (!(cm > 1.0f)) {
        return std::isfinite(cm);
    }
    return (dx * std::cos(heading) + dy * std::sin(heading)) / cm >= coneCos;
}

// A dash may go to him: not too far above or below.
inline bool Dashable(float dz) { return std::isfinite(dz) && std::fabs(dz) <= kDashHeight; }

}  // namespace tsv::allfoes
