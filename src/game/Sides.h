#pragma once

// Allies and enemies, by the game's own sides. No game code here, so it can be tested on its
// own (block_selftest).
//
// The game's +0x847D80 gives a person's side: 0 with no team component, 1 or 2 by whether his
// team is the hero's, 3 or 4 for a hero (RE-NOTES.md "May Jin hit it"). Which of 1 and 2 is
// Jin's own is not known statically, and the game's table lets Jin's weapon hit both, so the
// mod hit allies as it hit enemies: in bout 133 (the intro's beach fight, many samurai beside
// Jin against the Mongols) four real hits went into two samurai (60 health, none taken), and
// 18 of the mod's 69 LB presses were for a samurai's swing at a Mongol next to Jin.
//
// So the side that attacks Jin is learned: an attack whose hit is on Jin is an enemy's. Once
// kSure different people of one side have attacked him, and nobody of the other, a person of
// the other side (1 or 2) is an ally: the blade passes him by and the guard leaves his swings
// alone. Until then, or if both sides have attacked Jin, nobody is taken for an ally.

#include <cstdint>

namespace tsv::sides {

class Hostile {
public:
    static constexpr int kSure = 2;   // different attackers of one side
    static constexpr int kKept = 8;   // remembered per side

    // `who` attacked Jin; `side` is the game's for him (or anything else, which says nothing).
    // True when this made the hostile side known.
    bool NoteAttacker(uintptr_t who, int side) {
        if (!who || (side != 1 && side != 2)) {
            return false;
        }
        const int was = hostile();
        Side& s = sides_[side - 1];
        for (int i = 0; i < s.count; ++i) {
            if (s.who[i] == who) {
                return false;
            }
        }
        if (s.count < kKept) {
            s.who[s.count++] = who;
        }
        return was == 0 && hostile() != 0;
    }

    // The side that attacks Jin (1 or 2), or 0 while that is not known.
    int hostile() const {
        const int one = sides_[0].count, two = sides_[1].count;
        if (one >= kSure && two == 0) {
            return 1;
        }
        if (two >= kSure && one == 0) {
            return 2;
        }
        return 0;
    }

    // How many different people of a side (1 or 2) attacked Jin.
    int attackers(int side) const { return side == 1 || side == 2 ? sides_[side - 1].count : 0; }

    // Whether a person of this side is on Jin's.
    bool Ally(int side) const {
        const int h = hostile();
        return h != 0 && (side == 1 || side == 2) && side != h;
    }

    void Reset() { *this = Hostile(); }

private:
    struct Side {
        uintptr_t who[kKept] = {};
        int count = 0;
    };
    Side sides_[2];
};

}  // namespace tsv::sides
