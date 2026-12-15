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
//
// Bout 206 (2026-12-06) showed both inert. (a) The tag: the katana's rows of the light opener
// and the heavy attack hold none (the log said 0 for both): the tag is read from the row, or
// else from the game's own melee hits of Jin's katana (+0x871433, after the weapon's script
// had its say), or none. (b) Only melee nodes whose class has a response of context 1 or 2
// (or the data's flag bit 18, or node +0x4F8) listen to event 0x24 at all (+0xA843CC..
// +0xA84421): the only class that heard a real hit was a Sniper (class 32: 3 responses, none
// to being hit), and the Halberdmen and Elite Swordsmen of bouts 203 and 206 never did. So:
//   3. the same raise for the responses to Jin's attack ending on him (context 0, event 0x99,
//      fake_events.txt at the end of a VR swing) after a real hit;
//   4. the fallback: `most` real hits and, a grace later, still no response fired and nothing
//      in his node to play against an attack: his class's own react mode, as a response of
//      state 6 starts it (+0xA81770 picks the set, +0xA85000 starts it), taken back after
//      kHoldMs. His guard is the game's: block points, guard breaks and the guard cut stay.
//   Each enemy's line says which route made him defend (RouteText).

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
inline constexpr int kHisHitLanded = 1;
inline constexpr int kAttackEnded = 0;  // event 0x99: the key is the outcome's hash
// The node, as +0xA842D0 and +0xA85000 read it.
inline constexpr uintptr_t kNodeMode = 0x20C;         // 6: in a react mode
inline constexpr uintptr_t kNodeReactSet = 0x310;     // the react mode's set, or 0
inline constexpr uintptr_t kNodeReactionCount = 0x330;  // his reactions now (0x40 each at +0x328)
inline constexpr uintptr_t kNodeHears = 0x4F8;        // byte: listens to 0x24 anyway
inline constexpr int kReactMode = 6;
// The node's data (+0xA843CC, +0xA81770, +0xA88A80).
inline constexpr uintptr_t kDataFlags = 0x198;        // bit 18: listens to 0x24 anyway
inline constexpr uint32_t kDataHearsBit = 1u << 18;
inline constexpr uintptr_t kDataReactSetCount = 0x98;    // sets of 0x20 at +0x90
inline constexpr uintptr_t kDataReactRuleCount = 0x130;  // rules of 0x30 at +0x128
inline constexpr uintptr_t kDataStandingCount = 0x150;   // the always-on set, 0x30 each at +0x148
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

// A response the game would look at when Jin's attack on him ended (event 0x99,
// fake_events.txt), with the same stance rule.
inline bool ForAttackEnded(int context, int needStance, int stanceNow) {
    return context == kAttackEnded && (needStance == -1 || needStance == stanceNow);
}

// Whether his melee node listens to event 0x24 (hits) at all, as +0xA843CC..+0xA84421 decides
// when the node starts: the data's flag bit 18, the node's byte +0x4F8, or any response of
// context 1 (his hit landed) or 2 (he was hit). Without it no hit reaches the picker.
inline bool HearsHits(uint32_t dataFlags, bool nodeByte, const int* contexts, int count) {
    if ((dataFlags & kDataHearsBit) != 0 || nodeByte) {
        return true;
    }
    for (int i = 0; contexts && i < count; ++i) {
        if (contexts[i] == kHisHitLanded || contexts[i] == kWasHit) {
            return true;
        }
    }
    return false;
}

// A tag a hit may carry: not none, not 0.
inline bool UsableTag(uint64_t tag) { return tag != kNoTag && tag != 0; }

// Which tag a real hit carries for the ability it stands for: the katana's row's own (as
// +0x8713E6 reads it), else the tag the game's own melee hit of Jin's katana carried for that
// ability (seen at +0x871433: the row's, or the weapon script's, event 0x6E), else the last tag
// any game melee hit of his katana carried, else none.
enum class TagFrom { Row, Seen, Borrowed, None };
struct TagChoice {
    uint64_t tag = 0;
    TagFrom from = TagFrom::None;
};
inline TagChoice ChooseTag(uint64_t rowTag, uint64_t seenSame, uint64_t seenAny) {
    if (UsableTag(rowTag)) {
        return {rowTag, TagFrom::Row};
    }
    if (UsableTag(seenSame)) {
        return {seenSame, TagFrom::Seen};
    }
    if (UsableTag(seenAny)) {
        return {seenAny, TagFrom::Borrowed};
    }
    return {};
}
inline const char* TagFromText(TagFrom from) {
    switch (from) {
        case TagFrom::Row: return "the ability row's own";
        case TagFrom::Seen: return "what the game's own hit of this ability carried";
        case TagFrom::Borrowed: return "BORROWED from the last game hit of Jin's katana";
        case TagFrom::None: return "none: real hits carry the blade's only";
    }
    return "?";
}

// What made an enemy defend (the per-enemy log line).
enum class Route { None, BeingHit, AttackEnded, HisOwn, Fallback };
inline const char* RouteText(Route route) {
    switch (route) {
        case Route::BeingHit: return "the game's response to being hit (event 0x24)";
        case Route::AttackEnded:
            return "the game's response to Jin's attack ending on him (event 0x99, fake_events.txt)";
        case Route::HisOwn: return "his own reactions (a react mode or his standing set)";
        case Route::Fallback:
            return "the mod's fallback: his class's react mode (+0xA81770, +0xA85000)";
        case Route::None: return "no route";
    }
    return "?";
}

// The fallback's times (ms).
inline constexpr uint64_t kGraceMs = 700;    // after the hit that reached `most`: the game's
                                             // routes first (0x99 comes at the swing's end)
inline constexpr uint64_t kSeriesMs = 6000;  // real hits further apart are a new count
inline constexpr uint64_t kHoldMs = 4000;    // the mod's react mode is taken back after this
inline constexpr uint64_t kEndedMs = 2500;   // a 0x99 this soon after a real hit is for it

// One enemy's real hits, as his node update sees them.
struct FoeNow {
    int hits = 0;             // real hits in this count
    uint64_t sinceHitMs = 0;  // since the last of them
    bool fired = false;       // a response the mod raised has fired (its count went back)
    bool reactSet = false;    // his node is in a react mode (+0x310)
    int reactions = 0;        // reactions in his node's list (+0x330)
};
enum class Step { Nothing, Wait, Defends, Fallback, Over };
// Nothing: no count. Wait: not yet. Defends: he defends now (say by which route). Fallback:
// `most` real hits, a grace, and nothing to play: start his react mode (if `fallback`). Over:
// the count ends without a defence (fewer than `most` hits, too long ago; or no fallback).
// `most` 0 ("game"): looked at after each real hit, never the fallback.
inline Step Decide(const FoeNow& f, int most, bool fallback) {
    if (f.hits <= 0) {
        return Step::Nothing;
    }
    if (f.fired) {
        return Step::Defends;
    }
    const bool hasSome = f.reactSet || f.reactions > 0;
    const int needed = most > 0 ? most : 1;
    if (f.hits < needed) {
        return f.sinceHitMs > kSeriesMs ? Step::Over : Step::Wait;
    }
    if (f.sinceHitMs < kGraceMs) {
        return hasSome ? Step::Defends : Step::Wait;
    }
    if (hasSome) {
        return Step::Defends;
    }
    return fallback && most > 0 ? Step::Fallback : Step::Over;
}
// The mod's react mode is taken back after kHoldMs, only if it is still the mod's (the set the
// mod gave) and the node is not in the game's own react mode (state 6).
inline bool TakeBack(uint64_t sinceSetMs, bool stillOurs, int mode) {
    return stillOurs && mode != kReactMode && sinceSetMs >= kHoldMs;
}
// The guard rework (enemy_guards.txt `ai`, 2026-12-15): held while threatened. Taken back only
// after kHoldMs and kThreatQuietMs with no blade on him (NoteThreat), and at most kMostHoldMs.
inline constexpr uint64_t kThreatQuietMs = 1500;
inline constexpr uint64_t kMostHoldMs = 12000;
inline bool TakeBackThreat(uint64_t sinceSetMs, uint64_t sinceThreatMs, bool stillOurs, int mode) {
    if (!stillOurs || mode == kReactMode || sinceSetMs < kHoldMs) {
        return false;
    }
    return sinceSetMs >= kMostHoldMs || sinceThreatMs >= kThreatQuietMs;
}

// A real hit waiting for the game to deliver it (the hit is queued, +0x85AA40 -> +0x84D310, and
// its event comes later): the target and when (ms). Its response is raised once.
inline constexpr uint64_t kPendingMs = 1000;
inline bool Pending(uint64_t madeMs, uint64_t nowMs) {
    return madeMs != 0 && nowMs >= madeMs && nowMs - madeMs <= kPendingMs;
}

}  // namespace tsv::enemydefend
