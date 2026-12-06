#pragma once

// Enemies deciding to defend against real hits (enemy_defend.txt; docs/ENEMY-DEFEND.md). No game
// code here, so it can be tested on its own (enemy_defend_selftest). The game side is
// EnemyDefendGame.h.
//
// What the game does (static RE 2026-12-05, build v1053.9.1110.1020): every hit delivered to a
// person (+0x85ABE0) posts event 0x24 with the hit record. His melee behaviour node's handler
// (+0xA7F7C0) runs the response picker +0xA7DD30(node, 2, the hit's tags, hit): "he was hit".
// The node's data (node +0x28) has a table of responses (+0x70, 0x30 each, count +0x78); a
// response of context 2 whose keys meet one of the hit's tags counts the hit (the node's
// counters, node +0x2F0, one int per response) and, once the count reaches its threshold
// (+0x28), fires with its chance (+0x2C): his stance (+0x18), his state (+0x14; 6 a react mode,
// the reactions his node then plays against incoming attacks, his guard among them). Firing
// sets the count back to 0. So "how many hits before he defends" is the response's threshold
// and chance, per class (the node's data).
//
// The game's own melee hit (+0x871150) adds the tag of the attack's ability row (+0x68 of the
// katana's row of its key) to the hit (+0x871442 -> +0x8594A0), which brings the tags the
// responses look for. A real hit is built like a weapon's passive contact (+0x875510): only the
// blade's own tags, so the responses keyed to Jin's attacks never counted it. Now:
//   1. each real hit carries the tag of the attack it stands for (Jin's light opener, or his
//      heavy attack for a heavy swing), as the game's own hit does: the counts are the game's;
//   2. `most` (default 2): a response to being hit whose threshold is higher fires after at
//      most `most` real hits (its chance is still the game's), never sooner than the game's.

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::enemydefend {

// The node's data and a response (+0xA7DD30, +0xA7DE50..+0xA7DF09).
inline constexpr uintptr_t kNodeData = 0x28;
inline constexpr uintptr_t kNodePerson = 0x38;
inline constexpr uintptr_t kNodeStance = 0x2A0;
inline constexpr uintptr_t kNodeCounts = 0x2F0;     // int per response
inline constexpr uintptr_t kDataResponses = 0x70;   // entries of kResponseSize
inline constexpr uintptr_t kDataResponseCount = 0x78;
inline constexpr uintptr_t kResponseSize = 0x30;
inline constexpr uintptr_t kResponseKeys = 0x00;    // uint64_t*, count at +0x08
inline constexpr uintptr_t kResponseKeyCount = 0x08;
inline constexpr uintptr_t kResponseContext = 0x10;  // 0 an attack on him ended, 1 his hit landed, 2 he was hit
inline constexpr uintptr_t kResponseState = 0x14;    // 6: a react mode; -1 none
inline constexpr uintptr_t kResponseSetStance = 0x18;
inline constexpr uintptr_t kResponseNeedStance = 0x20;  // -1 any
inline constexpr uintptr_t kResponseFlags = 0x24;
inline constexpr uintptr_t kResponseThreshold = 0x28;
inline constexpr uintptr_t kResponseChance = 0x2C;
inline constexpr int kWasHit = 2;
inline constexpr int kMostResponses = 256;
inline constexpr int kMostKeys = 64;
// The katana's ability rows (+0x871150: [weapon+0x28] +0x350, count +0x358, 0xE0 each; the key
// at +0, the hit tag at +0x68).
inline constexpr uintptr_t kWeaponData = 0x28;
inline constexpr uintptr_t kAbilityRows = 0x350;
inline constexpr uintptr_t kAbilityRowCount = 0x358;
inline constexpr uintptr_t kAbilityRowSize = 0xE0;
inline constexpr uintptr_t kAbilityHitTag = 0x68;
inline constexpr uint64_t kNoTag = ~0ull;

inline constexpr int kDefaultMost = 2;
inline constexpr int kLargestMost = 9;

struct Settings {
    bool on = true;           // the tag on real hits
    int most = kDefaultMost;  // 0: the game's own counts only
};

// enemy_defend.txt. No file: on, at most 2 real hits. "off" or "0": off (real hits as before).
// "game": the tag only, the game's own counts. A number 1..9: at most that many real hits.
// Anything else: the default.
inline Settings Parse(const std::string& text, bool exists) {
    Settings s;
    if (!exists) {
        return s;
    }
    size_t at = 0;
    while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at]))) {
        ++at;
    }
    size_t end = at;
    while (end < text.size() && !std::isspace(static_cast<unsigned char>(text[end]))) {
        ++end;
    }
    std::string word = text.substr(at, end - at);
    for (char& c : word) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (word == "off" || word == "0" || word == "no") {
        s.on = false;
        s.most = 0;
    } else if (word == "game") {
        s.most = 0;
    } else if (!word.empty() && std::isdigit(static_cast<unsigned char>(word[0]))) {
        const long n = std::strtol(word.c_str(), nullptr, 10);
        s.most = n < 1 ? 1 : (n > kLargestMost ? kLargestMost : static_cast<int>(n));
    }
    return s;
}

// The count a response should have before the game counts this hit, so that it fires after at
// most `most` real hits: at least threshold - most, never below what it has, never at the
// threshold itself (the game's own count and chance fire it). Unchanged for `most` 0, or a
// threshold the game already reaches as soon.
inline int Raised(int count, int threshold, int most) {
    if (most <= 0 || threshold <= 1 || threshold > 10000 || count < 0 || count >= threshold) {
        return count;
    }
    int wanted = threshold - most;
    if (wanted > threshold - 1) {
        wanted = threshold - 1;
    }
    return count > wanted ? count : wanted;
}

// Whether a response's keys meet any of the hit's tags (-1 is no tag, as the game skips it).
inline bool KeysMeet(const uint64_t* keys, int keyCount, const uint64_t* tags, int tagCount) {
    if (!keys || !tags || keyCount <= 0 || tagCount <= 0) {
        return false;
    }
    for (int t = 0; t < tagCount; ++t) {
        if (tags[t] == kNoTag) {
            continue;
        }
        for (int k = 0; k < keyCount; ++k) {
            if (keys[k] == tags[t]) {
                return true;
            }
        }
    }
    return false;
}

// A response the game would look at for a hit on him now (+0xA7DE54..+0xA7DE6F): of being hit,
// and of any stance or of his stance now. Its flag 1 (+0xA7DE75) needs a test of the game's
// that is not read here; such a response is still raised, and the game then skips it as before.
inline bool ForBeingHit(int context, int needStance, int stanceNow) {
    return context == kWasHit && (needStance == -1 || needStance == stanceNow);
}

// A tag a hit may carry: not none, not 0.
inline bool UsableTag(uint64_t tag) { return tag != kNoTag && tag != 0; }

// A real hit waiting for the game to deliver it (the hit is queued, +0x85AA40 -> +0x84D310, and
// its event comes later): the target and when (ms). Its response is raised once.
inline constexpr uint64_t kPendingMs = 1000;
inline bool Pending(uint64_t madeMs, uint64_t nowMs) {
    return madeMs != 0 && nowMs >= madeMs && nowMs - madeMs <= kPendingMs;
}

}  // namespace tsv::enemydefend
