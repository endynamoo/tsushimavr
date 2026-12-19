#pragma once

// The game's item, unlock and tutorial notices stamped out at their source (items.txt `notices`;
// the owner, 2026-12-11: "we get the notification from our new UI, but ... it's not completely
// stamped out ... figure out how to finish stamping it out"). Pure logic, no Windows code:
// tests/item_grants_selftest.cpp. The game side is HudNoticesGame.cpp; docs/ITEMS-AND-INVENTORY.md
// 5.4 has the path and why it is safe.
//
// [static, build v1053.9.1110.1020] Every HUD message (83 kinds, the exe's names at +0x17BC2A0,
// below) reaches the screen through one place: ENQUEUE +0x6E5EF0(message, kind) sets the kind
// (message +0x30), finds its letterbox with +0x6EFAC0 (the message's own override +0x54, else the
// kind's row in the UI manager +0x348F7E0 + 0x598 + kind*0x18) and, when there is one, inserts
// the message with +0x6E6000 at +0x6E5FEA, that function's only caller. The game's own "no
// letterbox" (a row past 0x13) skips that call: the message is made and kept as before, it is
// just never shown. The hook (+0x6E5FE4, just before the insert) takes the same way out for a
// stamped kind: whatever script made it goes on as for a kind the HUD does not show.
//
// What came at 15:10:27 on 2026-12-11 (a loaded save, the card that slipped past the gear
// block): a script's time stop, then a HUD card, no SetGearAcquired call at all, with the arrows
// 0 -> 5 and Resolve 3 -> 4 in the same frame. So the card was not a gear grant: it was a HUD
// message of one of the kinds below (most likely AmmoUnlocked or a Tutorial), queued by a script
// the gear block does not see. Each insert is now logged with its kind, letterbox and caller.
#include <cstdint>

namespace tsv::hudnotice {

inline constexpr int kKinds = 83;  // ENQUEUE's cmp edx, 52h

// The kinds' names, as the exe has them (+0x17BC2A0, build v1053.9.1110.1020).
inline const char* KindName(int kind) {
    static const char* const kNames[kKinds] = {
        "SimpleDialog", "GearReceived", "AmmoUnlocked", "CharmSlotUnlocked", "QuestItemReceived",
        "TalentAwarded", "Showstopper", "ExamineItem", "MissionFailWarn", "Alert",
        "InputPrompt", "InputHint", "InputHintNoHud", "InputHintNoHudNoLetterbox", "AlertNudge",
        "InputChoice", "ReadSignpost", "OmiTraining", "ScreenHighlight", "DebuffActivated",
        "DebuffDeactivated", "Log", "PlayerJoined", "LogError", "LogSuccess",
        "PlayerMessage", "Loot", "LootAmmo", "LootCommon", "LootUncommon",
        "LootRare", "MagatamaTicker", "MenuTutorial", "MenuTitle", "ObjectiveFail",
        "ObjectiveComplete", "ObjectiveNew", "ObjectiveHide", "TaggedWaypoint", "PolycutInfo",
        "PolycutTitle", "SecondaryGeneric", "GhostToolUnlockReminder", "UnfollowedMissionUpdate",
        "GearUpgradeAvailable", "GearCosmeticAcquired", "GiftNew", "GiftAvailable", "MapUpdated",
        "CollectibleSetCollected", "CollectibleSetAllCollected", "CollectibleSetThresholdReached",
        "IngredientCollected", "CollectionsChlgkUpdated", "Tutorial", "Reminder", "ContextualTip",
        "RestoreTsushimaProgress", "RestoreTsushimaReward", "RestoreTsushimaNewTitle",
        "WindicatorChanged", "LegendsTierUp", "LegendsGetReward", "LegendsObjectiveSummary",
        "LegendsRewards", "LegendsCurrencyRewards", "LegendsPlayerDisconnected",
        "LegendsClassUnlockAvailable", "MissionStart", "DuelStart", "ActTitle", "HerodestDiscover",
        "PrefectureDiscover", "StrongholdDiscover", "QuaternaryDiscover", "HerodestAdvertise",
        "HerodestReentry", "QuaternaryReentry", "Standoff", "MinigameInstruction", "LegendsTutorial",
        "TeamfightCurse", "LegendsSecretSkin"};
    return kind >= 0 && kind < kKinds ? kNames[kind] : "?";
}

// What a kind tells the player about.
enum class Group : uint8_t { Item, Unlock, Tutorial, Other };

inline Group GroupOf(int kind) {
    switch (kind) {
        case 1:   // GearReceived
        case 4:   // QuestItemReceived
        case 45:  // GearCosmeticAcquired (a dye)
        case 46:  // GiftNew
        case 47:  // GiftAvailable
            return Group::Item;
        case 2:   // AmmoUnlocked (a new arrow or tool ammo)
        case 3:   // CharmSlotUnlocked
        case 5:   // TalentAwarded (a technique)
        case 42:  // GhostToolUnlockReminder (also GameMenuGame.cpp's row)
        case 44:  // GearUpgradeAvailable
            return Group::Unlock;
        case 17:  // OmiTraining
        case 32:  // MenuTutorial
        case 54:  // Tutorial
        case 55:  // Reminder
        case 56:  // ContextualTip
            return Group::Tutorial;
        default:
            return Group::Other;
    }
}

inline const char* GroupName(Group g) {
    switch (g) {
        case Group::Item: return "item";
        case Group::Unlock: return "unlock";
        case Group::Tutorial: return "tutorial";
        case Group::Other: return "other";
    }
    return "?";
}

// The pad's own words, which mean nothing in VR (the owner, 2026-12-17: "Make the UI changes"): the
// "STANDOFF" prompt and the button hints. The prompt itself still works; only its text is not shown.
inline constexpr int kInputHint = 11, kStandoff = 78;

// The pick-up tickers: Loot 26, LootAmmo 27, LootCommon 28, LootUncommon 29, LootRare 30 and
// IngredientCollected 52. The owner, 2026-12-18 (bout 407): "When I picked up a resource the game's
// resource banner pops up really big in white" and "it blocks the view substantially".
inline bool PickupKind(int kind) { return (kind >= 26 && kind <= 30) || kind == 52; }

// Stamped with no word about it: every item, unlock and tutorial kind, the two above, and the
// pick-up tickers (bout 407). The objectives, the other prompts (LOW HEALTH is an Alert, 9) and the
// story's titles stay the game's; `show <kind>` in items.txt brings any kind back.
inline bool StampedByDefault(int kind) {
    return GroupOf(kind) != Group::Other || kind == kInputHint || kind == kStandoff || PickupKind(kind);
}

// The name of a place entered again ("KOMODA TOWN"), at the bottom right: HerodestAdvertise,
// HerodestReentry, QuaternaryReentry. Bout 369's recording: fading in as the message comes, gone 6
// to 7 s later. The HUD's layer shows it where the titles are meanwhile (xr/HudMoves.h RegionMove).
inline bool RegionKind(int kind) { return kind >= 75 && kind <= 77; }
inline constexpr uint64_t kRegionMs = 7500;
inline bool RegionUp(uint64_t shownAt, uint64_t now) {
    return shownAt != 0 && now >= shownAt && now - shownAt < kRegionMs;
}

// items.txt's `notices` word.
enum class Mode : uint8_t {
    Stamp,  // the stamped kinds never reach a letterbox (the default)
    Keep,   // the game's own notices
    Probe,  // logged only, as Stamp would decide
};

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Stamp: return "stamp";
        case Mode::Keep: return "keep";
        case Mode::Probe: return "probe";
    }
    return "?";
}

// The kinds' set, as items.txt leaves it: the defaults, then `stamp <kind>` adds and `show <kind>`
// takes away (a number or the game's name, case ignored).
struct Kinds {
    uint64_t bits[2] = {0, 0};
    static Kinds Defaults() {
        Kinds k;
        for (int i = 0; i < kKinds; ++i) k.Set(i, StampedByDefault(i));
        return k;
    }
    bool Has(int kind) const {
        return kind >= 0 && kind < kKinds && ((bits[kind / 64] >> (kind % 64)) & 1u) != 0;
    }
    void Set(int kind, bool on) {
        if (kind < 0 || kind >= kKinds) return;
        const uint64_t bit = uint64_t{1} << (kind % 64);
        if (on) bits[kind / 64] |= bit;
        else bits[kind / 64] &= ~bit;
    }
    int Count() const {
        int n = 0;
        for (int i = 0; i < kKinds; ++i) n += Has(i) ? 1 : 0;
        return n;
    }
};

// A kind from items.txt: its number (0..82) or its name (case ignored); -1 when neither.
inline int KindFromWord(const char* w) {
    if (!w || !*w) return -1;
    bool digits = true;
    int n = 0;
    for (const char* p = w; *p; ++p) {
        if (*p < '0' || *p > '9' || n > 1000) {
            digits = false;
            break;
        }
        n = n * 10 + (*p - '0');
    }
    if (digits) return n < kKinds ? n : -1;
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    for (int k = 0; k < kKinds; ++k) {
        const char* a = KindName(k);
        const char* b = w;
        while (*a && *b && lower(*a) == lower(*b)) {
            ++a;
            ++b;
        }
        if (!*a && !*b) return k;
    }
    return -1;
}

enum class Verdict : uint8_t {
    Show,       // the game's insert as it came
    Stamp,      // not inserted: never shown
    WouldStamp, // probe: Stamp would have stamped it
};

inline Verdict Decide(Mode mode, const Kinds& kinds, int kind) {
    if (mode == Mode::Keep || !kinds.Has(kind)) return Verdict::Show;
    return mode == Mode::Probe ? Verdict::WouldStamp : Verdict::Stamp;
}

// The log's lines per kind: the first few of each kind in full, the rest counted.
inline constexpr int kLinesPerKind = 6;
inline constexpr int kMostLines = 300;

// A notice stamped this near a script's time stop is that stop's (PromptStopGame.cpp takes the
// stop away at once even with item_banner.txt's banner not in use).
inline constexpr uint64_t kStopPairMs = 3000;

inline bool Near(uint64_t a, uint64_t b, uint64_t window) {
    if (!a || !b) return false;
    return (a > b ? a - b : b - a) <= window;
}

}  // namespace tsv::hudnotice
