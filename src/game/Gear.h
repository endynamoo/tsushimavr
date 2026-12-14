#pragma once

// Legends gear in single player, the beta slice (gear.txt, docs/LEGENDS-GEAR.md section 6,
// architecture (a): a MOD-OWNED inventory). The owner, 2026-12-09: "As you kill enemies they
// drop kunai, smoke bombs (gear), you pick it up and put it on you, and drop your other one, or
// you can stash it ... this is where we start adding RPG elements. Pull them straight from
// Legends to keep it simple, then tweak."
//
// What is here (no game or Windows code, so it is tested on its own: tests/gear_selftest.cpp;
// the game's side is GearGame.cpp):
//   - the item: a kind from the Legends augment kinds we support (the game's AUGMENTK names:
//     `Kunai`, `SmokeBomb`, the katana stances `MeleeWater` .. `MeleeWind` and the legendary
//     katana `MeleeCrit`), a rarity with the game's own names (Common .. Legendary; Cursed and
//     Purified later), a level (Ki, 1 to 120) and ONE perk named by the hero stat it stands for
//     (`MeleeDamageScale`, `DamageVsOniScale`, `DoubleDamageChance`, `KunaiClipSize`,
//     `SmokeBombClipSize`), its value in a range per rarity;
//   - the drop roll on an enemy's death, by his hits-to-kill class (HitsToKill.h): a normal
//     enemy seldom drops, a brute or an elite more often, an Oni or a boss usually, with a
//     rarity one tier better;
//   - the equipped slots, as Legends' (the katana, Ghost Weapon 1 = the kunai pouch, Ghost
//     Weapon 2 = the smoke-bomb pouch): equipping into a slot gives back the item that was in
//     it, which the game's side drops at Jin's feet;
//   - the hip satchel: 6 items, the last put in is the first out;
//   - the effects: the katana's perk as a multiplier of the hits-to-kill floor, a pouch's clip
//     perk as the most of that gadget Jin carries (our max over the game's own);
//   - the save, tsushimavr_gear.json in the game folder: versioned, written through a temp file
//     and a rename, read strictly (a broken file is set aside, never half-used). Nothing of
//     the game's save is touched, so a broken file costs the gear, never the story.
//
// Armour (docs/ARMOUR.md section 4, the beta): a fourth kind, a piece of Jin's own gear system
// ({the gear kind (GEARK), the dye, the tier} and a rarity from the look), dropped by enemies
// by their tribe, worn by pressing it to the chest (a helmet or a mask to the head). It is
// DISPLAY ONLY: the game's SetDisplayedGearInSlot, never the cosmetic or tier setters, so the
// game's inventory and save are never written; the mod re-applies the look after the game's
// own refreshes, and its save keeps the choice. The old outfit drops at Jin's feet (his own,
// read from the game's worn gear, the first time a slot is taken).
//
// gear.txt: on with no file (the owner, 2026-12-09: "ship everything on"); "off" turns it
// off; "probe" adds the read-only probe of the game's own augment system (GearGame.cpp);
// "armour_probe" (or "armor_probe") the read-only probe of Jin's worn gear and the game's
// armour catalogue (docs/ARMOUR.md), which runs even with the gear off;
// "cosmetic:<LegendsSkin>=<hex>" the cosmetic id that shows a Legends skin (the Ash Samurai is
// WarriorDamage01) once armour_probe has found it: until then such a piece is kept, and its
// look is "pending probe".

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "game/HitsToKill.h"
#include "launcher/Json.h"

namespace tsv::gear {

// ---------------------------------------------------------------------------------------
// gear.txt

inline constexpr uint64_t kDefaultCosmetic = ~0ull;  // the game's "-1": the look's default dye
inline constexpr int kMostSkinCosmetics = 8;

struct SkinCosmetic {
    std::string skin;  // lower case (LEGSKINK name, e.g. "warriordamage01")
    uint64_t cosmetic = kDefaultCosmetic;
};

struct Config {
    bool on = true;
    bool probe = false;
    bool armourProbe = false;  // docs/ARMOUR.md: read only, on or off
    std::vector<SkinCosmetic> skins;  // `cosmetic:<skin>=<hex>`
};

namespace detail {
// "0x1A2B" or "1A2B": false for anything else (or none).
inline bool HexWord(const std::string& w, uint64_t* out) {
    size_t i = w.size() > 2 && w[0] == '0' && (w[1] == 'x' || w[1] == 'X') ? 2 : 0;
    if (i >= w.size() || w.size() - i > 16) return false;
    uint64_t v = 0;
    for (; i < w.size(); ++i) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(w[i])));
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
        v = v * 16 + static_cast<uint64_t>(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    *out = v;
    return true;
}
}  // namespace detail

// The cosmetic set for a Legends skin by gear.txt, or kDefaultCosmetic (not known).
inline uint64_t SkinCosmeticOf(const Config& c, const std::string& skin) {
    std::string low;
    for (const char ch : skin) low += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    for (const SkinCosmetic& s : c.skins) {
        if (s.skin == low) return s.cosmetic;
    }
    return kDefaultCosmetic;
}

inline Config Parse(const std::string& text, bool present) {
    Config c;
    if (!present) return c;
    std::string word;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (word == "off") c.on = false;
            else if (word == "on") c.on = true;
            else if (word == "probe") c.probe = true;
            else if (word == "armour_probe" || word == "armor_probe") c.armourProbe = true;
            else if (word.rfind("cosmetic:", 0) == 0) {
                const size_t eq = word.find('=');
                uint64_t id = 0;
                if (eq != std::string::npos && eq > 9 && detail::HexWord(word.substr(eq + 1), &id) &&
                    static_cast<int>(c.skins.size()) < kMostSkinCosmetics) {
                    const std::string skin = word.substr(9, eq - 9);
                    bool there = false;
                    for (SkinCosmetic& s : c.skins) {
                        if (s.skin == skin) {
                            s.cosmetic = id;
                            there = true;
                        }
                    }
                    if (!there) c.skins.push_back({skin, id});
                }
            }
            word.clear();
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    return c;
}

// ---------------------------------------------------------------------------------------
// The item.

enum class Kind : uint8_t { KunaiPouch, SmokePouch, Katana, Armour, Count };
inline constexpr int kKinds = static_cast<int>(Kind::Count);

enum class Rarity : uint8_t { Common, Uncommon, Rare, Epic, Legendary, Count };
inline constexpr int kRarities = static_cast<int>(Rarity::Count);

// The hero stats the perks are named after (the game's stat names, `hero + 0x43A8 + 4 * index`;
// docs/LEGENDS-GEAR.md 2.2). The index is the game's, for the probe's log.
enum class Stat : uint8_t {
    None,
    MeleeDamageScale,    // 120: +x of the katana's floor
    DamageVsOniScale,    // 224: +x of it on an Oni
    DoubleDamageChance,  // 40: a chance of twice the floor
    KunaiClipSize,       // 105: +n kunai over the game's most
    SmokeBombClipSize,   // 186: +n smoke bombs over it
    Count
};
inline constexpr int kStats = static_cast<int>(Stat::Count);

// The equipped slots (Legends' katana, Ghost Weapon 1 and 2), and the armour's: the game's own
// GEARSLOTK ArmorHead (helmets, hats, headbands), ArmorMaskHalf, ArmorMaskFull, ArmorChest.
enum class Slot : uint8_t { Katana, Gadget1, Gadget2, Head, MaskHalf, MaskFull, Chest, Count };
inline constexpr int kSlots = static_cast<int>(Slot::Count);

inline constexpr int kSatchelSize = 6;
inline constexpr int kLeastLevel = 1, kMostLevel = 120;
inline constexpr int kVersion = 1;
inline constexpr const char* kSaveName = "tsushimavr_gear.json";

// The game's craft item kinds (RE-NOTES.md "Arrows, darts and bombs").
inline constexpr int kCraftKunai = 15;
inline constexpr int kCraftSmoke = 16;
inline constexpr int kCraftSticky = 17;

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::KunaiPouch: return "kunai pouch";
        case Kind::SmokePouch: return "smoke-bomb pouch";
        case Kind::Katana: return "katana";
        case Kind::Armour: return "armour";
        default: return "?";
    }
}
inline const char* KindKey(Kind k) {  // the save's
    switch (k) {
        case Kind::KunaiPouch: return "kunai_pouch";
        case Kind::SmokePouch: return "smoke_pouch";
        case Kind::Katana: return "katana";
        case Kind::Armour: return "armour";
        default: return "?";
    }
}
inline const char* RarityName(Rarity r) {  // the game's own (+0x17C4A68)
    switch (r) {
        case Rarity::Common: return "Common";
        case Rarity::Uncommon: return "Uncommon";
        case Rarity::Rare: return "Rare";
        case Rarity::Epic: return "Epic";
        case Rarity::Legendary: return "Legendary";
        default: return "?";
    }
}
inline const char* StatName(Stat s) {  // the game's own (+0x17C57A0)
    switch (s) {
        case Stat::MeleeDamageScale: return "MeleeDamageScale";
        case Stat::DamageVsOniScale: return "DamageVsOniScale";
        case Stat::DoubleDamageChance: return "DoubleDamageChance";
        case Stat::KunaiClipSize: return "KunaiClipSize";
        case Stat::SmokeBombClipSize: return "SmokeBombClipSize";
        default: return "None";
    }
}
inline int StatIndex(Stat s) {
    switch (s) {
        case Stat::MeleeDamageScale: return 120;
        case Stat::DamageVsOniScale: return 224;
        case Stat::DoubleDamageChance: return 40;
        case Stat::KunaiClipSize: return 105;
        case Stat::SmokeBombClipSize: return 186;
        default: return -1;
    }
}
inline const char* SlotName(Slot s) {
    switch (s) {
        case Slot::Katana: return "katana";
        case Slot::Gadget1: return "ghost1";
        case Slot::Gadget2: return "ghost2";
        case Slot::Head: return "head";
        case Slot::MaskHalf: return "mask_half";
        case Slot::MaskFull: return "mask_full";
        case Slot::Chest: return "chest";
        default: return "?";
    }
}
// A kind's slot (armour: Chest; a piece's own is SlotOfItem's).
inline Slot SlotOf(Kind k) {
    return k == Kind::Katana ? Slot::Katana : k == Kind::KunaiPouch ? Slot::Gadget1
           : k == Kind::SmokePouch                                  ? Slot::Gadget2
                                                                    : Slot::Chest;
}

// --- Armour: the game's gear kinds (GEARK, the exe's enum at +0x17C07F0; docs/ARMOUR.md 1) --
inline constexpr int kGearKinds = 336;
inline constexpr int kChestSamurai = 270;
// The game's display slot (GEARSLOTK) of a gear kind: 0 helmets/hats/headbands (HeadHelmet01..
// HeadHelmetIntro, 0..105), 1 half masks (106..145), 2 full masks (the Oni masks .. Hashihime,
// 146..160), 3 chest armour (ChestSamurai .. ChestSakaiYoung, 270..291); -1 not a worn piece.
inline int GameSlotOf(int gearKind) {
    if (gearKind >= 0 && gearKind <= 105) return 0;
    if (gearKind >= 106 && gearKind <= 145) return 1;
    if (gearKind >= 146 && gearKind <= 160) return 2;
    if (gearKind >= 270 && gearKind <= 291) return 3;
    return -1;
}
inline Slot SlotOfGameSlot(int gameSlot) {
    switch (gameSlot) {
        case 0: return Slot::Head;
        case 1: return Slot::MaskHalf;
        case 2: return Slot::MaskFull;
        case 3: return Slot::Chest;
        default: return Slot::Count;
    }
}
inline bool HeadPiece(int gearKind) { return GameSlotOf(gearKind) >= 0 && GameSlotOf(gearKind) <= 2; }
// The craft item a pouch fills, -1 for a katana.
inline int CraftOf(Kind k) {
    return k == Kind::KunaiPouch ? kCraftKunai : k == Kind::SmokePouch ? kCraftSmoke : -1;
}

// What the armour's look is drawn from, for its rarity (docs/ARMOUR.md 4: a story base dye is
// Common or Uncommon, a merchant or shrine dye Rare, a Legends theme Epic, a crossover or the
// Legends Samurai Ash Legendary).
enum class Theme : uint8_t { Base, Merchant, Legends, Crossover, Count };
inline const char* ThemeName(Theme t) {
    switch (t) {
        case Theme::Base: return "story";
        case Theme::Merchant: return "merchant";
        case Theme::Legends: return "Legends";
        case Theme::Crossover: return "crossover";
        default: return "?";
    }
}

// The Legends augment kinds (the game's AUGMENTK names, +0x17C4D80) the slice uses.
inline constexpr const char* kKatanaStances[4] = {"MeleeWater", "MeleeMoon", "MeleeStone", "MeleeWind"};
inline constexpr const char* kLegendaryKatana = "MeleeCrit";  // Masamune's Edge
inline constexpr const char* kLegendaryKatanaName = "Masamune's Edge";

// The rarity's colour on its pickup (ours: Legends' colours were not in public sources):
// grey, green, blue, purple, gold. Multiplies the mesh's shading.
inline void RarityTint(Rarity r, float out[3]) {
    static constexpr float kTints[kRarities][3] = {
        {0.80f, 0.80f, 0.80f}, {0.45f, 1.00f, 0.45f}, {0.45f, 0.65f, 1.25f},
        {0.95f, 0.45f, 1.20f}, {1.35f, 1.05f, 0.35f}};
    const int i = static_cast<int>(r) < kRarities ? static_cast<int>(r) : 0;
    out[0] = kTints[i][0];
    out[1] = kTints[i][1];
    out[2] = kTints[i][2];
}

inline constexpr int kLeastTier = 1, kMostTier = 3;
inline constexpr int kMostDye = 63;

struct Item {
    uint32_t id = 0;  // 0: none (the slot keeps the game's own)
    Kind kind = Kind::KunaiPouch;
    Rarity rarity = Rarity::Common;
    int level = kLeastLevel;
    Stat stat = Stat::None;
    float value = 0.0f;
    std::string augment;  // the Legends augment kind; for armour the gear kind's name (ChestSakai)
    std::string name;     // a legendary's name, else empty; for armour its public name
    // Armour only:
    int gearKind = -1;                     // GEARK
    uint64_t cosmetic = kDefaultCosmetic;  // the dye's id when known (Jin's own: read)
    int dye = -1;       // else the dye's place in the look's list, found live; -1: `cosmetic`
    int tier = kLeastTier;
    Theme theme = Theme::Base;
    std::string skin;   // a Legends skin (LEGSKINK, e.g. WarriorDamage01): its cosmetic by gear.txt
    bool own = false;   // Jin's own outfit, given back by a swap
    bool Valid() const { return id != 0; }
};

// The slot an item goes in (armour by its gear kind); Slot::Count when none.
inline Slot SlotOfItem(const Item& item) {
    return item.kind == Kind::Armour ? SlotOfGameSlot(GameSlotOf(item.gearKind)) : SlotOf(item.kind);
}

// The rarity of an armour piece by its look (the doc's rule): a story outfit in its default dye
// and first tier Common; a better tier or one of its first four dyes Uncommon; its later dyes
// (the merchants' and shrines' sets come later in a look's list [guess, the probe's lists pair
// them]) and the merchant pieces Rare; a Legends theme Epic; a crossover or the Ash Legendary.
inline Rarity ArmourRarity(Theme theme, int dye, int tier) {
    switch (theme) {
        case Theme::Merchant: return Rarity::Rare;
        case Theme::Legends: return Rarity::Epic;
        case Theme::Crossover: return Rarity::Legendary;
        default:
            if (dye >= 4) return Rarity::Rare;
            if (dye >= 0 || tier >= 2) return Rarity::Uncommon;
            return Rarity::Common;
    }
}

// One perk's range: [low, high]; a clip size is a whole number.
struct Range {
    float low = 0.0f;
    float high = 0.0f;
};

inline bool WholePerk(Stat s) { return s == Stat::KunaiClipSize || s == Stat::SmokeBombClipSize; }

// The value range of `stat` at rarity `r`. Values from docs/LEGENDS-GEAR.md section 5 (+5..15%
// melee, +10..25% against Oni, 5..20% double damage: Masamune's Edge's 20% at Legendary; a
// clip +0..+3), spread over the five tiers so that a better tier is never worse.
inline Range PerkRange(Stat stat, Rarity r) {
    const int i = static_cast<int>(r) < kRarities ? static_cast<int>(r) : 0;
    static constexpr Range kMelee[kRarities] = {{0.03f, 0.05f}, {0.05f, 0.08f}, {0.08f, 0.11f},
                                                {0.11f, 0.13f}, {0.13f, 0.15f}};
    static constexpr Range kOni[kRarities] = {{0.05f, 0.10f}, {0.10f, 0.14f}, {0.14f, 0.18f},
                                              {0.18f, 0.22f}, {0.22f, 0.25f}};
    static constexpr Range kDouble[kRarities] = {{0.02f, 0.05f}, {0.05f, 0.08f}, {0.08f, 0.12f},
                                                 {0.12f, 0.16f}, {0.20f, 0.20f}};
    static constexpr Range kClip[kRarities] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 2.0f},
                                               {2.0f, 2.0f}, {3.0f, 3.0f}};
    switch (stat) {
        case Stat::MeleeDamageScale: return kMelee[i];
        case Stat::DamageVsOniScale: return kOni[i];
        case Stat::DoubleDamageChance: return kDouble[i];
        case Stat::KunaiClipSize:
        case Stat::SmokeBombClipSize: return kClip[i];
        default: return {};
    }
}

// The perks a kind may roll.
inline int PerksOf(Kind k, Stat out[3]) {
    switch (k) {
        case Kind::Katana:
            out[0] = Stat::MeleeDamageScale;
            out[1] = Stat::DamageVsOniScale;
            out[2] = Stat::DoubleDamageChance;
            return 3;
        case Kind::KunaiPouch: out[0] = Stat::KunaiClipSize; return 1;
        case Kind::SmokePouch: out[0] = Stat::SmokeBombClipSize; return 1;
        default: return 0;  // armour: the look (its perks are for later)
    }
}

inline bool PerkFits(Kind k, Stat s) {
    Stat perks[3];
    const int n = PerksOf(k, perks);
    for (int i = 0; i < n; ++i) {
        if (perks[i] == s) return true;
    }
    return false;
}

// A value put back in its range (a hand-edited save).
inline float ClampPerk(Stat s, Rarity r, float v) {
    const Range range = PerkRange(s, r);
    if (!std::isfinite(v)) v = range.low;
    v = v < range.low ? range.low : v > range.high ? range.high : v;
    return WholePerk(s) ? std::round(v) : v;
}

// ---------------------------------------------------------------------------------------
// Rolls. A small deterministic generator, so the rolls are tested.

struct Rng {
    uint32_t state = 0x9E3779B9u;
    explicit Rng(uint32_t seed = 0x9E3779B9u) : state(seed ? seed : 0x9E3779B9u) {}
    uint32_t Next() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }
    float Unit() { return static_cast<float>(Next() >> 8) / 16777216.0f; }  // [0, 1)
    int Below(int n) { return n > 0 ? static_cast<int>(Next() % static_cast<uint32_t>(n)) : 0; }
};

// The chance an enemy of class `k` drops anything: normal low, brute and elite medium, Oni and
// boss high.
inline float DropChance(hitskill::Kind k) {
    switch (k) {
        case hitskill::Kind::Normal: return 0.15f;
        case hitskill::Kind::Brute:
        case hitskill::Kind::Elite: return 0.35f;
        case hitskill::Kind::Oni:
        case hitskill::Kind::OniBrute: return 0.60f;
        case hitskill::Kind::Boss: return 1.00f;
        default: return 0.15f;
    }
}

// Rarity steps an enemy class adds (Oni, Oni brute and boss: one tier better).
inline int RarityBonus(hitskill::Kind k) {
    return k == hitskill::Kind::Oni || k == hitskill::Kind::OniBrute || k == hitskill::Kind::Boss ? 1 : 0;
}

// The rarity table: 60 / 25 / 10 / 4 / 1 %.
inline constexpr float kRarityOdds[kRarities] = {0.60f, 0.25f, 0.10f, 0.04f, 0.01f};

inline Rarity RollRarity(float unit, int bonus) {
    float sum = 0.0f;
    int r = kRarities - 1;
    for (int i = 0; i < kRarities; ++i) {
        sum += kRarityOdds[i];
        if (unit < sum) {
            r = i;
            break;
        }
    }
    r += bonus;
    return static_cast<Rarity>(r < kRarities ? r : kRarities - 1);
}

inline int BaseLevel(hitskill::Kind k) {
    switch (k) {
        case hitskill::Kind::Brute:
        case hitskill::Kind::Elite: return 30;
        case hitskill::Kind::Oni:
        case hitskill::Kind::OniBrute: return 40;
        case hitskill::Kind::Boss: return 50;
        default: return 20;
    }
}

// --- The armour drop table (docs/ARMOUR.md 4; the catalogue's rows resident in a story session)
// Who drops a piece: a bit each. Mongols drop the Mongol Commander's armour (rarely) and the
// plain outfits; samurai, ronin, bandits and pirates the clan armours; the Oni the Legends looks.
inline constexpr uint8_t kFromMongol = 1, kFromRonin = 2, kFromOni = 4, kFromAll = 7;

// The source of an enemy by the game's archetype flags (AnimalKind.h): the Oni tribe bit, the
// Japanese, samurai, ronin, bandit and pirate bits; else a Mongol. A boss: everyone's table.
inline uint8_t SourceOf(uint32_t flags, hitskill::Kind k) {
    if (k == hitskill::Kind::Boss) return kFromAll;
    if (flags & 0x408000u) return kFromOni;
    if (flags & (0x20000u | 0x40000u | 0x80000u | 0x100000u | 0x200000u)) return kFromRonin;
    return kFromMongol;
}

struct ArmourEntry {
    int gearKind;          // GEARK
    const char* gearName;  // the exe's
    const char* name;      // the public name (fextralife, powerpyx; ARMOUR.md 1), or ours
    Theme theme;
    uint8_t from;          // kFrom* bits
    const char* skin;      // a Legends skin (its cosmetic by gear.txt), else ""
};

inline constexpr ArmourEntry kArmourTable[] = {
    // The story's outfits (each: its default dye, its tiers, its dyes by place in its look).
    {271, "ChestBrokenSamurai", "Broken Armor", Theme::Base, kFromMongol | kFromRonin, ""},
    {274, "ChestRonin", "Ronin Attire", Theme::Base, kFromMongol | kFromRonin, ""},
    {281, "ChestTraveler", "Traveler's Attire", Theme::Base, kFromAll, ""},
    {270, "ChestSamurai", "Samurai Clan Armor", Theme::Base, kFromRonin | kFromOni, ""},
    {276, "ChestSakai", "Sakai Clan Armor", Theme::Base, kFromRonin, ""},
    {273, "ChestArcher", "Tadayori's Armor", Theme::Base, kFromMongol | kFromRonin, ""},
    {275, "ChestGosaku", "Gosaku's Armor", Theme::Base, kFromMongol | kFromRonin, ""},
    {278, "ChestKensei", "Kensei Armor", Theme::Base, kFromRonin, ""},
    {279, "ChestNinja", "Ghost Armor", Theme::Base, kFromRonin | kFromOni, ""},
    {0, "HeadHelmet01", "helmet 01", Theme::Base, kFromAll, ""},
    {1, "HeadHelmet02", "helmet 02", Theme::Base, kFromAll, ""},
    {2, "HeadHelmet03", "helmet 03", Theme::Base, kFromAll, ""},
    {3, "HeadHelmet04", "helmet 04", Theme::Base, kFromAll, ""},
    {106, "HeadMaskHalf01", "half mask 01", Theme::Base, kFromMongol | kFromRonin, ""},
    {107, "HeadMaskHalf02", "half mask 02", Theme::Base, kFromMongol | kFromRonin, ""},
    {108, "HeadMaskHalf03", "half mask 03", Theme::Base, kFromMongol | kFromRonin, ""},
    {109, "HeadMaskHalf04", "half mask 04", Theme::Base, kFromMongol | kFromRonin, ""},
    // Merchants' and the story's rare pieces.
    {280, "ChestMongol", "Mongol Commander's Armor", Theme::Merchant, kFromMongol, ""},
    {287, "ChestRyuzo", "Deadly Rival's Attire", Theme::Merchant, kFromRonin, ""},
    {288, "ChestIshikawa", "Archery Master's Attire", Theme::Merchant, kFromMongol | kFromRonin, ""},
    {157, "HeadTenguMask", "Tengu mask", Theme::Merchant, kFromAll, ""},
    {158, "HeadKibaFudoMask", "Kiba Fudo mask", Theme::Merchant, kFromAll, ""},
    // Legends: the Oni masks and the Samurai's Damaged skins (Blood, Ink: ARMOUR.md 1, a guess).
    {146, "HeadOniMask01", "Oni mask 01", Theme::Legends, kFromOni, ""},
    {147, "HeadOniMask02", "Oni mask 02", Theme::Legends, kFromOni, ""},
    {148, "HeadOniMask03", "Oni mask 03", Theme::Legends, kFromOni, ""},
    {149, "HeadOniMask04", "Oni mask 04", Theme::Legends, kFromOni, ""},
    {150, "HeadOniMask05", "Oni mask 05", Theme::Legends, kFromOni, ""},
    {151, "HeadOniMask06", "Oni mask 06", Theme::Legends, kFromOni, ""},
    {270, "ChestSamurai", "Legends Samurai, Blood", Theme::Legends, kFromOni, "WarriorDamage02"},
    {270, "ChestSamurai", "Legends Samurai, Ink", Theme::Legends, kFromOni, "WarriorDamage03"},
    // The Ash Samurai, the menu's (WarriorDamage01, hero_samurai_armor_legends_ash).
    {270, "ChestSamurai", "Legends Samurai, Ash", Theme::Crossover, kFromOni, "WarriorDamage01"},
};
inline constexpr int kArmourEntries = static_cast<int>(sizeof(kArmourTable) / sizeof(kArmourTable[0]));
inline constexpr const char* kAshSkin = "WarriorDamage01";

// Whether an entry can be drawn at rarity `r`: a story outfit Common to Rare (by dye and tier),
// the others at their theme's one.
inline bool EntryAt(const ArmourEntry& e, Rarity r) {
    if (e.theme == Theme::Base) return r <= Rarity::Rare;
    return ArmourRarity(e.theme, -1, kLeastTier) == r;
}

// Fills `item` (kind, gear kind, names, dye, tier, theme, skin, rarity) as an armour piece from
// the table for enemies of `from` at rarity `wanted` or, when that table has none at it, the
// nearest lower (then any). Its rarity is always ArmourRarity of what it got.
inline void RollArmour(Rng& rng, uint8_t from, Rarity wanted, Item* item) {
    int picks[kArmourEntries];
    int n = 0;
    Rarity r = wanted;
    for (int step = static_cast<int>(wanted); step >= 0 && n == 0; --step) {
        r = static_cast<Rarity>(step);
        for (int i = 0; i < kArmourEntries; ++i) {
            if ((kArmourTable[i].from & from) && EntryAt(kArmourTable[i], r)) picks[n++] = i;
        }
    }
    if (n == 0) {  // a source with nothing at all: the plain outfits
        for (int i = 0; i < kArmourEntries; ++i) {
            if (kArmourTable[i].theme == Theme::Base) picks[n++] = i;
        }
        r = Rarity::Common;
    }
    const ArmourEntry& e = kArmourTable[picks[rng.Below(n)]];
    item->kind = Kind::Armour;
    item->gearKind = e.gearKind;
    item->augment = e.gearName;
    item->name = e.name;
    item->theme = e.theme;
    item->skin = e.skin;
    item->cosmetic = kDefaultCosmetic;
    item->stat = Stat::None;
    item->value = 0.0f;
    item->dye = -1;
    item->tier = kLeastTier;
    if (e.theme == Theme::Base) {
        if (r == Rarity::Uncommon) {
            if (rng.Below(2) == 0) {
                item->tier = 2 + rng.Below(2);  // a better tier, the default dye
            } else {
                item->dye = rng.Below(4);  // one of its first dyes
                item->tier = kLeastTier + rng.Below(2);
            }
        } else if (r == Rarity::Rare) {
            item->dye = 4 + rng.Below(4);
            item->tier = kLeastTier + rng.Below(kMostTier);
        }
    } else if (!*e.skin) {
        item->tier = kLeastTier + rng.Below(kMostTier);
    }
    item->rarity = ArmourRarity(item->theme, item->dye, item->tier);
}

// The item an enemy of class `k` drops, or an invalid one (no drop). `id` is the new item's.
// `kinds` limits what may drop (a bit per Kind; 0: every kind). `from` is the enemy's source
// for armour (SourceOf).
inline Item RollDrop(Rng& rng, hitskill::Kind k, uint32_t id, uint32_t kinds = 0, uint8_t from = kFromMongol) {
    Item item;
    if (!(rng.Unit() < DropChance(k))) return item;
    int allowed[kKinds];
    int n = 0;
    for (int i = 0; i < kKinds; ++i) {
        if (kinds == 0 || (kinds & (1u << i))) allowed[n++] = i;
    }
    if (n == 0) return item;
    item.id = id;
    item.kind = static_cast<Kind>(allowed[rng.Below(n)]);
    item.rarity = RollRarity(rng.Unit(), RarityBonus(k));
    if (item.kind == Kind::Armour) {
        RollArmour(rng, from, item.rarity, &item);
    }
    item.level = BaseLevel(k) + 10 * static_cast<int>(item.rarity) + rng.Below(10);
    if (item.level > kMostLevel) item.level = kMostLevel;
    if (item.kind == Kind::Armour) return item;
    Stat perks[3];
    const int count = PerksOf(item.kind, perks);
    item.stat = perks[rng.Below(count)];
    if (item.kind == Kind::Katana && item.rarity == Rarity::Legendary) {
        item.stat = Stat::DoubleDamageChance;  // Masamune's Edge
        item.augment = kLegendaryKatana;
        item.name = kLegendaryKatanaName;
    } else if (item.kind == Kind::Katana) {
        item.augment = kKatanaStances[rng.Below(4)];
    } else {
        item.augment = item.kind == Kind::KunaiPouch ? "Kunai" : "SmokeBomb";
    }
    const Range range = PerkRange(item.stat, item.rarity);
    item.value = range.low + (range.high - range.low) * rng.Unit();
    if (WholePerk(item.stat)) {
        item.value = std::floor(range.low + (range.high - range.low + 1.0f) * rng.Unit());
        if (item.value > range.high) item.value = range.high;
    }
    return item;
}

// "#12 Rare armour \"Sakai Clan Armor\" (ChestSakai, dye 5, tier 2), Ki 52"
inline std::string DescribeArmour(const Item& item) {
    char look[96];
    if (!item.skin.empty()) {
        std::snprintf(look, sizeof(look), "Legends skin %s", item.skin.c_str());
    } else if (item.dye >= 0) {
        std::snprintf(look, sizeof(look), "dye %d, tier %d", item.dye, item.tier);
    } else if (item.cosmetic != kDefaultCosmetic) {
        std::snprintf(look, sizeof(look), "cosmetic %016llX, tier %d", static_cast<unsigned long long>(item.cosmetic),
                      item.tier);
    } else {
        std::snprintf(look, sizeof(look), "default dye, tier %d", item.tier);
    }
    char text[256];
    std::snprintf(text, sizeof(text), "#%u %s armour \"%s\"%s (%s %d, %s; %s), Ki %d", item.id, RarityName(item.rarity),
                  item.name.c_str(), item.own ? " (Jin's own)" : "", item.augment.c_str(), item.gearKind, look,
                  ThemeName(item.theme), item.level);
    return text;
}

// "Rare katana (MeleeStone), Ki 52: MeleeDamageScale +9.6%"
inline std::string Describe(const Item& item) {
    if (item.kind == Kind::Armour) return DescribeArmour(item);
    char perk[64];
    if (WholePerk(item.stat)) {
        std::snprintf(perk, sizeof(perk), "%s +%d", StatName(item.stat), static_cast<int>(item.value));
    } else {
        std::snprintf(perk, sizeof(perk), "%s +%.1f%%", StatName(item.stat), item.value * 100.0f);
    }
    char text[192];
    std::snprintf(text, sizeof(text), "#%u %s %s%s%s (%s), Ki %d: %s", item.id,
                  RarityName(item.rarity), KindName(item.kind), item.name.empty() ? "" : " \"",
                  item.name.empty() ? "" : (item.name + "\"").c_str(), item.augment.c_str(),
                  item.level, perk);
    return text;
}

// ---------------------------------------------------------------------------------------
// The inventory: what is worn and what is in the satchel (things on the ground are not kept:
// they are the world's).

struct Inventory {
    uint32_t nextId = 1;
    Item equipped[kSlots];
    std::vector<Item> satchel;  // the last is on top

    uint32_t NewId() {
        if (nextId == 0) nextId = 1;
        return nextId++;
    }
    const Item& In(Slot s) const { return equipped[static_cast<int>(s)]; }
};

// Equips `item` into its slot; the item that was there comes back in `old` (invalid if none),
// to be dropped at Jin's feet.
inline void Equip(Inventory& inv, const Item& item, Item* old) {
    const Slot s = SlotOfItem(item);
    if (s == Slot::Count) {  // not a piece that is worn: given back as it came
        *old = item;
        return;
    }
    Item& slot = inv.equipped[static_cast<int>(s)];
    *old = slot;
    slot = item;
}

// Into the satchel: false when it is full (the item stays in the hand).
inline bool Stash(Inventory& inv, const Item& item) {
    if (static_cast<int>(inv.satchel.size()) >= kSatchelSize || !item.Valid()) return false;
    inv.satchel.push_back(item);
    return true;
}

// Out of the satchel: the last put in. False when it is empty.
inline bool TakeOut(Inventory& inv, Item* out) {
    if (inv.satchel.empty()) return false;
    *out = inv.satchel.back();
    inv.satchel.pop_back();
    return true;
}

// Why a pouch may not be equipped: Jin has not unlocked that gadget (his most of it, the hero
// +0x40D8 + kind*4, is 0: the game will not let him select it). `gameMost` -1: not known (let
// it through: the game's count is the judge). Nullptr: it may.
inline const char* Refusal(const Item& item, int gameMost) {
    if (item.kind == Kind::Armour && SlotOfItem(item) == Slot::Count) return "not a piece you can wear";
    if (CraftOf(item.kind) < 0) return nullptr;
    if (gameMost == 0) {
        return item.kind == Kind::KunaiPouch ? "you have not unlocked the kunai yet"
                                             : "you have not unlocked the smoke bomb yet";
    }
    return nullptr;
}

// --- The VR menu's actions (InGameMenuEquipment.h; GearGame's request queue runs them) ------
// Pieces are named by id, so a page drawn a moment ago never acts on the wrong one.

// Where piece `id` is in the satchel, -1 if not there.
inline int SatchelIndex(const Inventory& inv, uint32_t id) {
    for (size_t i = 0; id && i < inv.satchel.size(); ++i) {
        if (inv.satchel[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

// The slot piece `id` is worn in, Slot::Count if not worn.
inline Slot WornSlot(const Inventory& inv, uint32_t id) {
    for (int s = 0; id && s < kSlots; ++s) {
        if (inv.equipped[s].id == id) return static_cast<Slot>(s);
    }
    return Slot::Count;
}

// Wears satchel piece `id`: out of the satchel and into its slot; what was worn there goes into
// the satchel in its place (there is room: the worn piece left one). `*worn` the piece, `*old`
// what it replaced (invalid: none). False, nothing changed: not in the satchel, or not a piece
// that is worn.
inline bool WearFromSatchel(Inventory& inv, uint32_t id, Item* worn, Item* old) {
    const int i = SatchelIndex(inv, id);
    if (i < 0) return false;
    const Item item = inv.satchel[static_cast<size_t>(i)];
    if (SlotOfItem(item) == Slot::Count) return false;
    inv.satchel.erase(inv.satchel.begin() + i);
    Equip(inv, item, old);
    if (old->Valid()) inv.satchel.insert(inv.satchel.begin() + i, *old);
    *worn = item;
    return true;
}

// Puts worn piece `id` into the satchel (the slot goes back to the game's own). False, nothing
// changed: not worn, or the satchel is full.
inline bool StashWorn(Inventory& inv, uint32_t id, Item* moved) {
    const Slot s = WornSlot(inv, id);
    if (s == Slot::Count || static_cast<int>(inv.satchel.size()) >= kSatchelSize) return false;
    Item& slot = inv.equipped[static_cast<int>(s)];
    *moved = slot;
    inv.satchel.push_back(slot);
    slot = Item{};
    return true;
}

// Takes piece `id` out of the inventory, worn or in the satchel, to drop it at the feet. False:
// not there. `*wasWorn`: it was worn.
inline bool TakeAway(Inventory& inv, uint32_t id, Item* out, bool* wasWorn) {
    const Slot s = WornSlot(inv, id);
    if (s != Slot::Count) {
        *out = inv.equipped[static_cast<int>(s)];
        inv.equipped[static_cast<int>(s)] = Item{};
        *wasWorn = true;
        return true;
    }
    const int i = SatchelIndex(inv, id);
    if (i < 0) return false;
    *out = inv.satchel[static_cast<size_t>(i)];
    inv.satchel.erase(inv.satchel.begin() + i);
    *wasWorn = false;
    return true;
}

// ---------------------------------------------------------------------------------------
// Effects.

// The most of a pouch's gadget Jin carries: the game's own most plus its clip perk; -1 when no
// pouch of ours is worn for that craft kind, or the game's most is not known.
inline int Capacity(const Inventory& inv, int craftKind, int gameMost) {
    const Slot slot = craftKind == kCraftKunai ? Slot::Gadget1 : craftKind == kCraftSmoke ? Slot::Gadget2 : Slot::Count;
    if (slot == Slot::Count || gameMost < 0) return -1;
    const Item& pouch = inv.In(slot);
    if (!pouch.Valid()) return -1;
    const int bonus = WholePerk(pouch.stat) ? static_cast<int>(pouch.value) : 0;
    return gameMost + (bonus > 0 ? bonus : 0);
}

// The game's count setter is about to write `wanted` over `was`: what the worn pouch makes of
// it. Above the pouch's capacity: the capacity. A refill to the game's own most (or above):
// the pouch's capacity, so a clip perk outlasts the game's refills. Else as the game wants.
// `capacity` -1: no pouch of ours, the game's.
inline int ClampCount(int was, int wanted, int gameMost, int capacity) {
    if (capacity < 0 || wanted < 0) return wanted;
    if (wanted > capacity) return capacity;
    if (wanted > was && gameMost >= 0 && wanted >= gameMost && capacity > wanted) return capacity;
    return wanted;
}

// The katana's perk on the hits-to-kill floor (HitsToKill.h Floor): 1 + MeleeDamageScale;
// against the Oni tribe (oni, oni_brute) 1 + DamageVsOniScale; DoubleDamageChance: twice the
// floor when `unit` (0 to 1) is under the chance (`*doubled` says so). 1 with no katana of ours.
inline float FloorScale(const Item& katana, hitskill::Kind kind, float unit, bool* doubled = nullptr) {
    if (doubled) *doubled = false;
    if (!katana.Valid() || katana.kind != Kind::Katana || !std::isfinite(katana.value)) return 1.0f;
    switch (katana.stat) {
        case Stat::MeleeDamageScale: return 1.0f + katana.value;
        case Stat::DamageVsOniScale:
            return kind == hitskill::Kind::Oni || kind == hitskill::Kind::OniBrute ? 1.0f + katana.value : 1.0f;
        case Stat::DoubleDamageChance:
            if (unit < katana.value) {
                if (doubled) *doubled = true;
                return 2.0f;
            }
            return 1.0f;
        default: return 1.0f;
    }
}

// ---------------------------------------------------------------------------------------
// Where a held item goes when the hand lets it go (or, for the satchel, takes out of it).
// The places are in Jin's model space (cm), as torso_gadgets measures them.

enum class Spot : uint8_t { Kunai, Smoke, Chest, Hilt, Hip, Satchel, Torso, Head, Count };
inline constexpr int kSpots = static_cast<int>(Spot::Count);

inline constexpr float kEquipReach = 15.0f;    // cm from a body slot's place
inline constexpr float kSatchelReach = 14.0f;  // cm from the satchel's
inline constexpr float kHeadReach = 20.0f;     // cm from the head's place (a helmet held to it)
inline constexpr float kTorsoReach = 20.0f;    // cm from the chest's middle (armour pressed to it)

inline const char* SpotName(Spot s) {
    switch (s) {
        case Spot::Kunai: return "the kunai's place on the left forearm";
        case Spot::Smoke: return "the smoke bomb's place on the belt, left of the gourd";
        case Spot::Chest: return "the sticky bomb's place on the belt, front right";
        case Spot::Hilt: return "the katana's hilt";
        case Spot::Hip: return "the katana's place at the left hip";
        case Spot::Satchel: return "the satchel on the right hip";
        case Spot::Torso: return "the middle of the chest";
        case Spot::Head: return "the head";
        default: return "?";
    }
}

inline float SpotReach(Spot s) {
    return s == Spot::Head ? kHeadReach : s == Spot::Torso ? kTorsoReach : kEquipReach;
}

// Whether a spot is a body slot for `kind`.
inline bool SlotSpot(Kind kind, Spot s) {
    switch (kind) {
        case Kind::KunaiPouch: return s == Spot::Kunai || s == Spot::Chest;
        case Kind::SmokePouch: return s == Spot::Smoke || s == Spot::Chest;
        case Kind::Katana: return s == Spot::Hilt || s == Spot::Hip;
        case Kind::Armour: return s == Spot::Torso || s == Spot::Chest;  // a piece's own: ItemSpot
        default: return false;
    }
}

// Whether a spot is a body slot for this item: armour to the chest (its middle, or the gadget
// place on the right chest), a helmet or a mask to the head; the rest by kind.
inline bool ItemSpot(const Item& item, Spot s) {
    if (item.kind != Kind::Armour) return SlotSpot(item.kind, s);
    if (SlotOfItem(item) == Slot::Count) return false;
    return HeadPiece(item.gearKind) ? s == Spot::Head : (s == Spot::Torso || s == Spot::Chest);
}

struct Places {
    bool known[kSpots] = {};
    float at[kSpots][3] = {};
};

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

enum class Release : uint8_t { Drop, Equip, Stash };

// A hand at `hand` lets go of an item: its own body slot first (the nearest within its reach,
// SpotReach), then the satchel (within kSatchelReach), else it drops. `*spot` says which.
inline Release Decide(const Item& item, const float hand[3], const Places& places, Spot* spot) {
    float best = 1e9f;
    Spot found = Spot::Count;
    for (int i = 0; i < kSpots; ++i) {
        const Spot s = static_cast<Spot>(i);
        if (!places.known[i] || !ItemSpot(item, s)) continue;
        const float d = Distance(hand, places.at[i]);
        if (std::isfinite(d) && d <= SpotReach(s) && d < best) {
            best = d;
            found = s;
        }
    }
    if (found != Spot::Count) {
        *spot = found;
        return Release::Equip;
    }
    const int satchel = static_cast<int>(Spot::Satchel);
    if (places.known[satchel] && Distance(hand, places.at[satchel]) <= kSatchelReach) {
        *spot = Spot::Satchel;
        return Release::Stash;
    }
    *spot = Spot::Count;
    return Release::Drop;
}
inline Release Decide(Kind kind, const float hand[3], const Places& places, Spot* spot) {
    Item item;
    item.kind = kind;
    if (kind == Kind::Armour) item.gearKind = kChestSamurai;
    return Decide(item, hand, places, spot);
}

// Whether an empty hand's press at `hand` reaches into the satchel.
inline bool InSatchel(const float hand[3], const Places& places) {
    const int satchel = static_cast<int>(Spot::Satchel);
    return places.known[satchel] && Distance(hand, places.at[satchel]) <= kSatchelReach;
}

// ---------------------------------------------------------------------------------------
// The save (tsushimavr_gear.json), as docs/LEGENDS-GEAR.md section 5:
// { "version": 1, "next_id": 42,
//   "equipped": { "katana": 7, "ghost1": 12, "ghost2": 0 },
//   "satchel": [ 15, 21 ],
//   "items": [ { "id": 7, "kind": "katana", "augment": "MeleeCrit", "name": "Masamune's Edge",
//                "rarity": "Legendary", "level": 60,
//                "perks": [ { "stat": "DoubleDamageChance", "value": 0.2 } ] } ] }
// Id 0 is the game's own, so an empty or missing file means vanilla.

inline std::string Escape(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            out += ' ';
        } else {
            out += c;
        }
    }
    return out;
}

inline void WriteArmour(std::string& out, const Item& item) {
    char head[200];
    std::snprintf(head, sizeof(head), "    { \"id\": %u, \"kind\": \"armour\", \"augment\": \"", item.id);
    out += head;
    out += Escape(item.augment);
    out += "\", \"name\": \"";
    out += Escape(item.name);
    char mid[320];
    std::snprintf(mid, sizeof(mid),
                  "\", \"rarity\": \"%s\", \"level\": %d,\n      \"gear_kind\": %d, \"cosmetic\": \"%016llX\", "
                  "\"dye\": %d, \"tier\": %d, \"theme\": \"%s\", \"own\": %s, \"skin\": \"",
                  RarityName(item.rarity), item.level, item.gearKind, static_cast<unsigned long long>(item.cosmetic),
                  item.dye, item.tier, ThemeName(item.theme), item.own ? "true" : "false");
    out += mid;
    out += Escape(item.skin);
    out += "\", \"perks\": [] }";
}

inline void WriteItem(std::string& out, const Item& item) {
    if (item.kind == Kind::Armour) {
        WriteArmour(out, item);
        return;
    }
    char head[160];
    std::snprintf(head, sizeof(head), "    { \"id\": %u, \"kind\": \"%s\", \"augment\": \"", item.id,
                  KindKey(item.kind));
    out += head;
    out += Escape(item.augment);
    out += "\", \"name\": \"";
    out += Escape(item.name);
    char tail[200];
    std::snprintf(tail, sizeof(tail),
                  "\", \"rarity\": \"%s\", \"level\": %d,\n      \"perks\": [ { \"stat\": \"%s\", "
                  "\"value\": %.4f } ] }",
                  RarityName(item.rarity), item.level, StatName(item.stat), item.value);
    out += tail;
}

inline std::string ToJson(const Inventory& inv) {
    std::string out = "{ \"version\": " + std::to_string(kVersion) +
                      ", \"next_id\": " + std::to_string(inv.nextId) + ",\n  \"equipped\": { ";
    for (int s = 0; s < kSlots; ++s) {
        out += "\"";
        out += SlotName(static_cast<Slot>(s));
        out += "\": " + std::to_string(inv.equipped[s].id);
        out += s + 1 < kSlots ? ", " : " },\n";
    }
    out += "  \"satchel\": [";
    for (size_t i = 0; i < inv.satchel.size(); ++i) {
        out += (i ? ", " : " ") + std::to_string(inv.satchel[i].id);
    }
    out += inv.satchel.empty() ? "],\n" : " ],\n";
    out += "  \"items\": [\n";
    bool first = true;
    const auto add = [&](const Item& item) {
        if (!item.Valid()) return;
        if (!first) out += ",\n";
        first = false;
        WriteItem(out, item);
    };
    for (const Item& item : inv.equipped) add(item);
    for (const Item& item : inv.satchel) add(item);
    out += "\n  ] }\n";
    return out;
}

namespace detail {
inline bool Number(const json::Value& v, double* out) {
    if (v.type != json::Value::Type::Number || v.text.empty()) return false;
    char* end = nullptr;
    const double d = std::strtod(v.text.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(d)) return false;
    *out = d;
    return true;
}
inline bool Id(const json::Value& v, uint32_t* out) {
    double d = 0.0;
    if (!Number(v, &d) || d < 0.0 || d > 4.0e9 || d != std::floor(d)) return false;
    *out = static_cast<uint32_t>(d);
    return true;
}
template <typename E, int N>
bool Named(const json::Value& v, const char* (*name)(E), E* out) {
    if (!v.IsString()) return false;
    for (int i = 0; i < N; ++i) {
        if (v.text == name(static_cast<E>(i))) {
            *out = static_cast<E>(i);
            return true;
        }
    }
    return false;
}
}  // namespace detail

// Reads a save. False (with `*error`) for a file that is not the save at all: not JSON, not an
// object, or another version. Within a good file, an item that makes no sense (an unknown kind
// or rarity, a perk its kind cannot have, a repeated id) is left out and counted in `*skipped`;
// values are put back in their ranges; equipped ids must name an item of the right slot; the
// satchel keeps its first 6. `*inv` is vanilla (empty) on false.
inline bool FromJson(const std::string& text, Inventory* inv, std::string* error, int* skipped = nullptr) {
    *inv = Inventory{};
    if (skipped) *skipped = 0;
    json::Value root;
    std::string why;
    if (!json::Parse(text, &root, &why)) {
        *error = "not JSON (" + why + ")";
        return false;
    }
    if (!root.IsObject()) {
        *error = "not an object";
        return false;
    }
    double version = 0.0;
    if (!detail::Number(root["version"], &version) || static_cast<int>(version) != kVersion) {
        *error = "no version 1";
        return false;
    }
    std::vector<Item> items;
    int bad = 0;
    const json::Value& list = root["items"];
    for (const json::Value& v : list.items) {
        Item item;
        bool ok = v.IsObject() && detail::Id(v["id"], &item.id) && item.id != 0;
        ok = ok && detail::Named<Kind, kKinds>(v["kind"], KindKey, &item.kind);
        ok = ok && detail::Named<Rarity, kRarities>(v["rarity"], RarityName, &item.rarity);
        const json::Value& perks = v["perks"];
        if (ok && item.kind == Kind::Armour) {
            // A piece: a gear kind Jin wears, its look's fields in their ranges.
            double gk = -1.0, dye = -1.0, tier = 1.0;
            ok = detail::Number(v["gear_kind"], &gk) && gk == std::floor(gk) &&
                 GameSlotOf(static_cast<int>(gk)) >= 0;
            if (ok) {
                item.gearKind = static_cast<int>(gk);
                if (detail::Number(v["dye"], &dye)) {
                    const int d = static_cast<int>(dye);
                    item.dye = d < 0 ? -1 : d > kMostDye ? kMostDye : d;
                }
                if (detail::Number(v["tier"], &tier)) {
                    const int t = static_cast<int>(tier);
                    item.tier = t < kLeastTier ? kLeastTier : t > kMostTier ? kMostTier : t;
                }
                uint64_t cosmetic = kDefaultCosmetic;
                if (v["cosmetic"].IsString() && detail::HexWord(v["cosmetic"].text, &cosmetic)) item.cosmetic = cosmetic;
                Theme theme = Theme::Base;
                if (detail::Named<Theme, static_cast<int>(Theme::Count)>(v["theme"], ThemeName, &theme)) {
                    item.theme = theme;
                }
                item.own = v["own"].IsTrue();
                if (v["skin"].IsString()) {
                    for (const char c : v["skin"].text.substr(0, 32)) {
                        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') item.skin += c;
                    }
                }
                item.stat = Stat::None;
                item.value = 0.0f;
            }
        } else if (ok && perks.IsArray() && !perks.items.empty()) {
            const json::Value& p = perks.items[0];
            double value = 0.0;
            ok = detail::Named<Stat, kStats>(p["stat"], StatName, &item.stat) &&
                 PerkFits(item.kind, item.stat) && detail::Number(p["value"], &value);
            item.value = ClampPerk(item.stat, item.rarity, static_cast<float>(value));
        } else {
            ok = false;
        }
        double level = 0.0;
        if (ok && detail::Number(v["level"], &level)) {
            const int l = static_cast<int>(level);
            item.level = l < kLeastLevel ? kLeastLevel : l > kMostLevel ? kMostLevel : l;
        }
        if (ok && v["augment"].IsString()) item.augment = v["augment"].text.substr(0, 40);
        if (ok && v["name"].IsString()) item.name = v["name"].text.substr(0, 60);
        for (const Item& other : items) {
            ok = ok && other.id != item.id;
        }
        if (ok) {
            items.push_back(item);
        } else {
            ++bad;
        }
    }
    const auto find = [&](uint32_t id, Item* out) {
        for (Item& item : items) {
            if (item.id == id && id != 0) {
                *out = item;
                item.id = 0;  // used: never twice
                return true;
            }
        }
        return false;
    };
    const json::Value& equipped = root["equipped"];
    for (int s = 0; s < kSlots; ++s) {
        uint32_t id = 0;
        Item item;
        if (detail::Id(equipped[SlotName(static_cast<Slot>(s))], &id) && id != 0) {
            if (find(id, &item) && static_cast<int>(SlotOfItem(item)) == s) {
                inv->equipped[s] = item;
            } else {
                ++bad;
            }
        }
    }
    for (const json::Value& v : root["satchel"].items) {
        uint32_t id = 0;
        Item item;
        if (static_cast<int>(inv->satchel.size()) < kSatchelSize && detail::Id(v, &id) && find(id, &item)) {
            inv->satchel.push_back(item);
        } else {
            ++bad;
        }
    }
    uint32_t most = 0;
    for (const Item& item : inv->equipped) most = item.id > most ? item.id : most;
    for (const Item& item : inv->satchel) most = item.id > most ? item.id : most;
    uint32_t next = 0;
    detail::Id(root["next_id"], &next);
    inv->nextId = next > most ? next : most + 1;
    if (skipped) *skipped = bad;
    return true;
}

// ---------------------------------------------------------------------------------------
// The look of a worn piece (display only; GearGame.cpp calls the game's SetDisplayedGearInSlot
// with it). What the game's look asset of the piece's gear kind offers is read live: its tier
// count and its cosmetics (ids) in order.

struct WornLook {
    int slot = -1;    // GEARSLOTK 0..3
    int kind = -1;    // GEARK
    uint64_t cosmetic = kDefaultCosmetic;
    int tier = kLeastTier;
};

enum class LookState : uint8_t { Ready, NotWorn, PendingSkin, PendingLook };

inline const char* LookStateName(LookState s) {
    switch (s) {
        case LookState::Ready: return "ready";
        case LookState::NotWorn: return "not a worn piece";
        case LookState::PendingSkin: return "look pending probe (the Legends skin's cosmetic id is not known)";
        case LookState::PendingLook: return "look pending probe (the gear kind's look is not loaded)";
        default: return "?";
    }
}

// `lookFound`: the gear kind has a def and its look asset was found; `tiers` its tier count;
// `cosmetics` its `count` ids in order; `skinCosmetic` the gear.txt id for the piece's Legends
// skin (kDefaultCosmetic: not known). A dye past the list wraps round it.
inline LookState ResolveLook(const Item& item, bool lookFound, int tiers, const uint64_t* cosmetics, int count,
                             uint64_t skinCosmetic, WornLook* out) {
    *out = WornLook{};
    if (item.kind != Kind::Armour || GameSlotOf(item.gearKind) < 0) return LookState::NotWorn;
    out->slot = GameSlotOf(item.gearKind);
    out->kind = item.gearKind;
    if (!item.skin.empty() && skinCosmetic == kDefaultCosmetic) return LookState::PendingSkin;
    if (!lookFound) return LookState::PendingLook;
    if (!item.skin.empty()) {
        out->cosmetic = skinCosmetic;
    } else if (item.dye >= 0 && cosmetics && count > 0) {
        out->cosmetic = cosmetics[item.dye % count];
    } else {
        out->cosmetic = item.cosmetic;
    }
    int t = item.tier < kLeastTier ? kLeastTier : item.tier;
    if (tiers > 0 && t > tiers) t = tiers;
    out->tier = t;
    return LookState::Ready;
}

// Whether the game's displayed record {kind, cosmetic, tier} is the look (else re-applied).
inline bool SameLook(const WornLook& want, int kind, uint64_t cosmetic, int tier) {
    return want.kind == kind && want.cosmetic == cosmetic && want.tier == tier;
}

// Writes `text` to `path` through `path`.tmp and a rename over the old file, so a crash leaves
// the old save or the new one, never half of one. False (with `*error`) when it could not.
inline bool WriteAtomic(const std::filesystem::path& path, const std::string& text, std::string* error) {
    std::filesystem::path temp = path;
    temp += ".tmp";
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (!file) {
            *error = "the temp file could not be opened";
            return false;
        }
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.flush();
        if (!file) {
            *error = "the temp file could not be written";
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);  // replaces the old one
    if (ec) {
        *error = "the rename failed (" + ec.message() + ")";
        std::filesystem::remove(temp, ec);
        return false;
    }
    return true;
}

}  // namespace tsv::gear
