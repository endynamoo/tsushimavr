#pragma once

// An enemy plays one of his own reactions, driven by the game, with nothing on Jin
// (2026-12-06). The owner, that night: "That's exactly what we're trying to figure out right
// now, is how to get that block animation to play." So when his guard stops the player's blade
// (RealHit.cpp, EnemyGuard.h), he plays the game's own Blocked reaction (code 9), and a guarded
// VR swing looks like a real block. Behind the same calls, for Kage-Kubi (docs/KAGE-KUBI.md):
// his Kill reaction (code 2) at the cut, a connecting kill the game plays; the mod's killing hit
// stays the fallback. No game code here, so it can be tested on its own
// (enemy_reaction_selftest). The game side is EnemyReactionGame.cpp.
//
// How the game does it (static RE 2026-12-06, build v1053.9.1110.1020; the steps came from a
// written spec of another mod's findings, every address read again here in our exe):
//   1. His half of an outcome: +0xB4ED70(his set [person +0x1720], code, attacker, person) gives
//      an entry whose +8 is the reaction's resource (Describe asks it so, +0xB18C2E..+0xB18C58).
//   2. An action from the resource: StartActionByHash +0x58D1D0(person, kind 0x3E9, hash, db)
//      looks the hash up in a db, checks the resource's kind (+0x10) is kind..last of the
//      kind's record (+0x58D1F0: a table of 0xA0-byte records, filled at run time), then
//      tail-jumps to +0x9EBC40(resource, person, 0), which makes the action. We have the
//      resource already, so we make the same kind check and call +0x9EBC40 ourselves.
//   3. A sequence-driven action (its class, vtable +0x20, is 0x13E or 0x13F, +0xB0D767) needs
//      its timing sequence before it starts: +0xA2E360(action, seq, 0), as the game's own pair
//      start does (+0xB0D799). Without one it "sits in an empty default state and ends".
//   4. Launch: +0x9EF590(action) (+0xB0D949).
// The sequence (0x480 bytes): segments of 0xB0, their count at +0x420 (1 to 6). The game builds
// one with +0xA1FC20 (init: the sync and timing fields -1, no segments), then a first segment,
// then +0xA22CC0(resource, mask, seq) follows the resource's states from it to the end (up to 6
// segments; mask +0: one byte per state, 1 allowed). The first segment is written the way the
// game appends one (+0xA23143..+0xA232C3), verified byte for byte at start (FirstSegment).
// Its state is the first one with a sync tag (kind 0x17, +0xB3DAB0(state, 0x17, -1)), as the
// game's own builder looks for it (+0xA29C13).
//
// Untested in the headset: the log says what each step did (`reaction:` lines).

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace tsv::enemyreaction {

// The outcome codes of the reaction lookup (0 Damage, 2 Kill, 9 Blocked, 10 Reversed ...).
inline constexpr int kKill = 2;
inline constexpr int kBlocked = 9;
inline constexpr int kMostCode = 31;

// The person and his melee component.
inline constexpr uintptr_t kReactionSet = 0x1720;  // his half of each outcome
inline constexpr uintptr_t kRemoving = 0xE2;       // byte: & 0x18 while he is being removed
inline constexpr uint8_t kRemovingBits = 0x18;
inline constexpr uintptr_t kAnimator = 0x2F8;      // +0x9EBC40 reads it with no check
inline constexpr uintptr_t kComp = 0x9C8;
inline constexpr uintptr_t kMoveState = 0x500;     // in the comp: -1 when he runs no move
inline constexpr uintptr_t kPairState = 0x10B0;    // in the comp: -1 when he is in no pair
inline constexpr uintptr_t kHealth = 0x1974;
inline constexpr uintptr_t kEntryResource = 0x08;  // in the lookup's entry
inline constexpr uintptr_t kResourceKind = 0x10;
inline constexpr uintptr_t kResourceId = 0x18;     // u64, the action's id (action +0x28 is it)
inline constexpr uintptr_t kResourceStates = 0x58;  // handles: [i] -> state
inline constexpr uintptr_t kResourceStateCount = 0x60;
inline constexpr uintptr_t kResourceTiming = 0x150;  // 0x20 per state, the int at +0x10
inline constexpr uintptr_t kResourceTimingCount = 0x158;
inline constexpr uintptr_t kTimingEntrySize = 0x20;
inline constexpr uintptr_t kTimingValue = 0x10;
inline constexpr uintptr_t kStateClips = 0xA0;    // int
inline constexpr int kActionKind = 0x3E9;          // StartActionByHash's kind
inline constexpr uintptr_t kKindRecord = 0xA0;     // the kind table's stride
inline constexpr int kSyncTag = 0x17;
inline constexpr int kMostStates = 512;            // more: not a reaction we read right

// The sequence (+0xA1FC20, +0xA22CC0, +0xA2E360).
inline constexpr size_t kSequenceSize = 0x480;
inline constexpr size_t kSegmentSize = 0xB0;
inline constexpr int kMostSegments = 6;
inline constexpr size_t kSegmentCount = 0x420;  // int
inline constexpr size_t kSequenceAt = 0x430;    // int: 0
inline constexpr size_t kSequenceTime = 0x434;  // float: 0, where the first segment starts
inline constexpr size_t kSequenceSync = 0x458;  // int: -1, no sync group
// In a segment.
inline constexpr size_t kSegState = 0x00;
inline constexpr size_t kSegWeights = 0x04;  // floats, one per clip of the state
inline constexpr int kMostWeights = 32;
inline constexpr size_t kSegWeightCount = 0x84;
inline constexpr size_t kSegTime = 0x88;
inline constexpr size_t kSegTiming = 0x8C;
inline constexpr size_t kSegRate = 0x90;
inline constexpr size_t kSegTail = 0xA0;  // 16 bytes of 0

inline bool TakesSequence(int actionClass) { return actionClass == 0x13E || actionClass == 0x13F; }

// StartActionByHash's check of a resource's kind (+0x58D1F0): from `kind` to the last kind of
// its record. An empty table (0) takes nothing.
inline bool KindFits(int type, int kind, int last) { return last >= kind && type >= kind && type <= last; }

template <typename T>
inline void Put(uint8_t* at, T value) {
    std::memcpy(at, &value, sizeof(T));
}
template <typename T>
inline T Get(const uint8_t* at) {
    T value{};
    std::memcpy(&value, at, sizeof(T));
    return value;
}

// The first segment, as the game appends one (+0xA23143..+0xA232C3): the state, a weight of 1
// for its first clip and 0 for the rest when it has more than one clip (none when it has one),
// the time 0, its timing value (`timing`, from the resource's table or the game's default) and
// a rate of 1. The sequence's own fields as a fresh one starts: at 0, from 0, no sync group.
// `seq` was set up by the game's init (+0xA1FC20) first.
inline void FirstSegment(uint8_t* seq, int state, int clips, int32_t timing) {
    uint8_t* seg = seq;
    std::memset(seg, 0, kSegmentSize);
    Put<int32_t>(seg + kSegState, state);
    int count = 0;
    if (clips > 1) {
        count = clips < kMostWeights ? clips : kMostWeights;
        Put<float>(seg + kSegWeights, 1.0f);
    }
    Put<int32_t>(seg + kSegWeightCount, count);
    Put<float>(seg + kSegTime, 0.0f);
    Put<int32_t>(seg + kSegTiming, timing);
    Put<float>(seg + kSegRate, 1.0f);
    Put<int32_t>(seq + kSegmentCount, 1);
    Put<int32_t>(seq + kSequenceAt, 0);
    Put<float>(seq + kSequenceTime, 0.0f);
    Put<int32_t>(seq + kSequenceSync, -1);
}

inline int SegmentCount(const uint8_t* seq) { return Get<int32_t>(seq + kSegmentCount); }

// What the game finished is one it can play: 1 to 6 segments, each on a state of the resource.
inline bool SequenceUsable(const uint8_t* seq, int states) {
    const int count = SegmentCount(seq);
    if (count < 1 || count > kMostSegments) {
        return false;
    }
    for (int i = 0; i < count; ++i) {
        const int state = Get<int32_t>(seq + i * kSegmentSize + kSegState);
        if (state < 0 || state >= states) {
            return false;
        }
    }
    return Get<int32_t>(seq + kSequenceSync) == -1;
}

// What is read of him before his reaction is asked for.
struct Person {
    bool person = false;    // a person on foot (the person vtable)
    bool removing = false;  // +0xE2 & 0x18
    bool animator = false;  // +0x2F8
    bool set = false;       // +0x1720
    bool alive = false;     // health above 0
    int moveState = -1;     // comp +0x500
    int pairState = -1;     // comp +0x10B0
    bool comp = false;
};

// Why he may not play the reaction `code` now, or nullptr. A block plays only when he is idle
// (no move of his, no pair: the game would fight over his body); the kill at Kage-Kubi's cut
// takes him in a move of his, never in a pair.
// `overMove`: he breaks an attack of his own off for it (EnemyAIReact.h break_off), as the game's own hurt does.
inline const char* Refused(const Person& p, int code, bool overMove = false) {
    if (!p.person) return "not a person on foot";
    if (p.removing) return "he is being removed";
    if (!p.animator) return "he has no animator";
    if (!p.set) return "he has no reactions";
    if (!p.alive) return "he is dead";
    if (!p.comp) return "his melee component cannot be read";
    if (p.pairState != -1) return "he is in a pair";
    if (code != kKill && !overMove && p.moveState != -1) return "he is in a move of his own";
    return nullptr;
}

// A guarded swing plays his block only when no other reaction of the game's plays for it: his
// paired deflect (FakeAttack DeflectAtContact), a stagger or a guard break (RealHit WearGuard).
// Never in Mushin: the owner, bout 220, on Jin locked into paired and blocking animations:
// "better if we just don't have animations and are just able to keep slicing through". The
// block is his action alone, on his own body: no pair, so Jin's body stays the player's.
inline const char* GuardSkip(bool deflect, bool gameReaction, bool mushin) {
    if (mushin) return "Mushin is on (no animations in Mushin)";
    if (deflect) return "his paired deflect plays";
    if (gameReaction) return "the game's own reaction to the hit plays (a stagger or a break)";
    return nullptr;
}

// Not twice on the same man within kGapMs: one block per stopped swing, not one per image.
inline constexpr uint64_t kGapMs = 450;
inline constexpr int kRemembered = 8;
struct Recent {
    uintptr_t person[kRemembered] = {};
    uint64_t at[kRemembered] = {};
    bool May(uintptr_t who, uint64_t now) const {
        for (int i = 0; i < kRemembered; ++i) {
            if (person[i] == who && now - at[i] < kGapMs) {
                return false;
            }
        }
        return true;
    }
    void Note(uintptr_t who, uint64_t now) {
        int slot = 0;
        for (int i = 0; i < kRemembered; ++i) {
            if (person[i] == who) {
                slot = i;
                break;
            }
            if (at[i] < at[slot]) {
                slot = i;
            }
        }
        person[slot] = who;
        at[slot] = now;
    }
};

// The switches. enemy_block_anim.txt: the block, on with no file; "off" in it turns it off, a
// number plays that reaction code instead (to try others). kage_kill_anim.txt: the kill at
// Kage-Kubi's cut, OFF with no file (untested); there (empty) it is on, "off" turns it off, a
// number plays that code.
struct Switch {
    bool on = false;
    int code = 0;
};
inline Switch ParseSwitch(const std::string& text, bool exists, bool onWithoutFile, int code) {
    Switch s{exists || onWithoutFile, code};
    if (!exists) {
        return s;
    }
    std::string lower;
    for (char c : text) {
        lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    size_t at = 0;
    while (at < lower.size()) {
        while (at < lower.size() && std::isspace(static_cast<unsigned char>(lower[at]))) ++at;
        size_t end = at;
        while (end < lower.size() && !std::isspace(static_cast<unsigned char>(lower[end]))) ++end;
        const std::string word = lower.substr(at, end - at);
        at = end;
        if (word.empty() || word[0] == '#') {
            break;
        }
        if (word == "off" || word == "no") {
            s.on = false;
        } else if (word == "on") {
            s.on = true;
        } else if (std::isdigit(static_cast<unsigned char>(word[0]))) {
            const long value = std::strtol(word.c_str(), nullptr, 10);
            if (value >= 0 && value <= kMostCode) {
                s.code = static_cast<int>(value);
            }
        }
    }
    return s;
}
inline Switch ParseBlock(const std::string& text, bool exists) {
    return ParseSwitch(text, exists, true, kBlocked);
}
inline Switch ParseKill(const std::string& text, bool exists) {
    return ParseSwitch(text, exists, false, kKill);
}

}  // namespace tsv::enemyreaction
