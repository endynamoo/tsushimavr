#pragma once

// What kind of game object the blade met, by the number its type getter returns (slot +0x20
// of its vtable, `mov eax, N; ret`, as for people's 14 to 17 in RE-NOTES.md), and the
// breakable props that a real swing may break (prop_hits.txt, docs/BLADE-TREES.md). No game
// code here, so it can be tested on its own (blade_layers_selftest).
//
// The numbers follow the order of the class names in the exe's name table (C... from
// CBasic 0): CStep 14, CHero 15, CHorse 16 and CStepSwap 17 match what was seen live
// [static + live]; the others are [static] from the same table.

#include <cstdint>
#include <cstring>

namespace tsv::propkind {

inline constexpr int kBreakable = 34;          // CBreakable: crates, pots, lanterns, ...
inline constexpr int kBreakableFragment = 35;  // CBreakableFragment: a broken piece
inline constexpr int kLiveGrowthSet = 12;      // CLiveGrowthSet: placed plants (bamboo?)

inline const char* Name(int type) {
    switch (type) {
        case 0: return "CBasic";
        case 1: return "CSpawnable";
        case 2: return "CLo";
        case 3: return "CTriggerable";
        case 4: return "CTriggerableGroup";
        case 5: return "CFill";
        case 9: return "CXo";
        case 11: return "CSo";
        case 12: return "CLiveGrowthSet";
        case 13: return "CPo";
        case 14: return "CStep";
        case 15: return "CHero";
        case 16: return "CHorse";
        case 17: return "CStepSwap";
        case 18: return "CBird";
        case 22: return "CDoor";
        case 24: return "CGadget";
        case 25: return "CItemContainer";
        case 27: return "CWaterVolume";
        case 29: return "CAmmo";
        case 30: return "CBomb";
        case 31: return "CMissile";
        case 32: return "CGrenade";
        case 33: return "CBullet";
        case 34: return "CBreakable";
        case 35: return "CBreakableFragment";
        case 36: return "CDismemberFragment";
        case 37: return "CBarrier";
        case 38: return "CCart";
        case 39: return "CWagon";
        case 40: return "CRope";
        case 44: return "CLadder";
        case 90: return "CConstrained";
        case 92: return "CParticleFragment";
        default: return type < 0 ? "not known" : "other";
    }
}

// The number a type getter returns, from its first bytes: `mov eax, imm32; ret` or
// `xor eax, eax; ret`. -1 if it is not such a getter.
inline int TypeFromGetter(const uint8_t* code) {
    if (!code) {
        return -1;
    }
    if (code[0] == 0xB8 && code[5] == 0xC3) {
        int32_t value = 0;
        std::memcpy(&value, code + 1, sizeof(value));
        return value >= 0 && value < 4096 ? value : -1;
    }
    if (code[0] == 0x33 && code[1] == 0xC0 && code[2] == 0xC3) {
        return 0;
    }
    if (code[0] == 0x31 && code[1] == 0xC0 && code[2] == 0xC3) {
        return 0;
    }
    return -1;
}

// What a real swing may break (the game's own hit is sent to it): breakables and their
// pieces. Not doors, carts, barriers, ropes or people.
inline bool Breakable(int type) { return type == kBreakable || type == kBreakableFragment; }

// Which props one swing has already hit: each once a swing.
class SwingHits {
public:
    static constexpr int kSize = 16;
    // True the first time this swing; a new swing number forgets the others.
    bool First(uint32_t swing, uintptr_t prop) {
        if (swing != swing_) {
            swing_ = swing;
            count_ = 0;
        }
        if (!prop) {
            return false;
        }
        for (int i = 0; i < count_; ++i) {
            if (props_[i] == prop) {
                return false;
            }
        }
        if (count_ >= kSize) {
            return false;
        }
        props_[count_++] = prop;
        return true;
    }

private:
    uint32_t swing_ = 0xFFFFFFFFu;
    uintptr_t props_[kSize] = {};
    int count_ = 0;
};

// The blade stops at breakables only while it moves slower than a swing (a push or a poke):
// a cut goes on through, as the game breaks them (cm/s; a swing starts at 300, Swing.h).
inline constexpr float kCutThrough = 300.0f;
inline bool StopsAtBreakable(float tipSpeed, bool propHits) {
    return !propHits || tipSpeed < kCutThrough;
}

}  // namespace tsv::propkind
