#pragma once

// Inventory v2 (docs/INVENTORY-3D.md): which of the game's meshes shows an item (game/Gear.h), a slot
// left to the game's own piece, or the game's own katana, tanto and bow. Pure: item_model_selftest
// checks that every name here is in game/ItemModelIndex.h.
//
// What is known and what is a guess (the honest part):
//   - The meshes are the game's own by their file names (gapack_meshes.psarc). Which one the game
//     itself uses for a given gear kind is NOT read from the game: the stances' katanas, the helmets'
//     and the half masks' numbers are matched to the meshes by us, a stand-in per look. The Oni,
//     Tengu and Kiba Fudo masks, the Mongol weapons and the kunai pair are the meshes of those names.
//   - Jin's own katana, tanto and bow: the mesh the game draws for them was not found by name;
//     katana_shimura_geom, tanto_kaede_geom and bow_medium_hero_rank1_geom stand in.
//   - Chest armour (a skinned set in its rest pose), charms and the smoke-bomb pouch (no mesh of their
//     own) have no model: the menu shows their picture (the menu art's icon) instead.

#include <cstring>
#include <string>

#include "game/Gear.h"
#include "game/ItemModel.h"
#include "game/ItemModelIndex.h"

namespace tsv::itemmodel {

// The mesh names (game/ItemModelIndex.h kMeshes).
inline constexpr const char* kOwnKatana = "katana_shimura_geom";
inline constexpr const char* kOwnTanto = "tanto_kaede_geom";
inline constexpr const char* kOwnBow = "bow_medium_hero_rank1_geom";
inline constexpr const char* kKunaiPair = "hero_ghost_throwing_dagger";

inline int IndexOf(const char* mesh) {
    if (!mesh || !*mesh) return -1;
    for (int i = 0; i < index::kMeshCount; ++i) {
        if (std::strcmp(index::kMeshes[i].name, mesh) == 0) return i;
    }
    return -1;
}

// A katana by its stance (Gear.h kKatanaStances, kLegendaryKatana).
inline const char* KatanaMesh(const std::string& augment) {
    // Three whole katanas were found (blade and hilt in one mesh); katana_adachi_geom, katana_masako_geom
    // and katana_ryuzo_geom are hilts (their blades other meshes), iyo_sword_geom a fitting: not used.
    if (augment == "MeleeWater") return "katana_shimura_geom";
    if (augment == "MeleeMoon") return "katana_kaede_geom";
    if (augment == "MeleeStone") return "katana_disciple_geom";
    if (augment == "MeleeWind") return "katana_shimura_geom";
    if (augment == gear::kLegendaryKatana) return "katana_kaede_geom";  // Masamune's Edge (its gold rim tells it)
    return kOwnKatana;
}

// A kept weapon by its game weapon type (WeaponTypes.h); "" for none (the icon).
inline const char* TakenMesh(int type) {
    switch (type) {
        case 6: return "tanto_ryuzo_geom";                // tanto
        case 7: return "wakizashi_prop";                  // an enemy's katana-class blade
        case 8: case 44: return "mongol_t3_sword_geom";    // saber, hook sword
        case 9: case 45: case 49: return "mongol_t5_sword_geom";
        case 15: case 16: case 47: case 48: case 53: case 59: return "mongol_t3_spear_geom";  // the poles
        case 17: case 56: return "mongol_shield_rank1_geom";  // round shield, buckler
        case 18: return "mongol_shield_heavy_geom";           // tall shield
        case 46: return "mongol_dagger_grenader_01_geom";
        case 50: return "mongol_t5_large_axe_geom";
        default: return "";  // the mace, the torch and the rest: no mesh known
    }
}

// An armour piece by its gear kind's name (Gear.h kArmourTable gearName); "" for none.
inline const char* ArmourMesh(const std::string& gearName) {
    struct Pair {
        const char* gear;
        const char* mesh;
    };
    static constexpr Pair kPairs[] = {
        {"HeadHelmet01", "hero_sakai_armor_rank1_helmet"},
        {"HeadHelmet02", "hero_samurai_elite_helmet"},
        {"HeadHelmet03", "hero_monkey_armor_helmet_rank_1"},
        {"HeadHelmet04", "hero_kamakura_armor_helmet"},
        {"HeadMaskHalf01", "hero_mask_half_cloth"},
        {"HeadMaskHalf02", "hero_mask_half_skull"},
        {"HeadMaskHalf03", "hero_mask_half_menpo"},
        {"HeadMaskHalf04", "hero_mask_half_wolf"},
        {"HeadTenguMask", "hero_mask_tengu_crow"},
        {"HeadKibaFudoMask", "hero_mask_kibafudo"},
        {"HeadOniMask01", "hero_oni_mask_01"},
        {"HeadOniMask02", "hero_oni_mask_02"},
        {"HeadOniMask03", "hero_oni_mask_03"},
        {"HeadOniMask04", "hero_oni_mask_04"},
        {"HeadOniMask05", "hero_oni_mask_05"},
        {"HeadOniMask06", "hero_oni_mask_01"},
    };
    for (const Pair& p : kPairs) {
        if (gearName == p.gear) return p.mesh;
    }
    return "";  // chest pieces and anything else
}

// Head gear (worn on the hero's head: the model's own front is his): ItemModel.h HeadPose.
inline bool IsHeadGear(const char* mesh) {
    return mesh && (std::strncmp(mesh, "hero_mask", 9) == 0 || std::strncmp(mesh, "hero_oni_mask", 13) == 0 ||
                    std::strstr(mesh, "helmet") != nullptr);
}

// The pose a mesh's model is shown in: head gear from its front, anything else by its shape.
inline Pose PoseFor(const char* mesh, const Model& m) { return IsHeadGear(mesh) ? HeadPose(m) : PoseOf(m); }

// The mesh that shows `item`, "" when it has none (the menu draws its icon).
inline const char* MeshOf(const gear::Item& item) {
    switch (item.kind) {
        case gear::Kind::Katana: return KatanaMesh(item.augment);
        case gear::Kind::KunaiPouch: return kKunaiPair;
        case gear::Kind::Taken: return TakenMesh(item.type);
        case gear::Kind::Armour: return ArmourMesh(item.augment);
        default: return "";  // charms, the smoke-bomb pouch
    }
}

// The menu art's icon for an item or a slot when there is no model (feat/menu-art's MenuArt.h names,
// 2026-12-18: katana, kunai_pouch, smoke_pouch, helmet, half_mask, mask, armour, back, charm, taken,
// tanto, bow; a name it lacks: only the cell's frame is drawn).
inline const char* IconOf(gear::Slot s) {
    switch (s) {
        case gear::Slot::Katana: return "katana";
        case gear::Slot::Gadget1: return "kunai_pouch";
        case gear::Slot::Gadget2: return "smoke_pouch";
        case gear::Slot::Head: return "helmet";
        case gear::Slot::MaskHalf: return "half_mask";
        case gear::Slot::MaskFull: return "mask";
        case gear::Slot::Chest: return "armour";
        case gear::Slot::Back: return "back";
        case gear::Slot::Charm1:
        case gear::Slot::Charm2:
        case gear::Slot::Charm3: return "charm";
        default: return "";
    }
}

inline const char* IconOf(const gear::Item& item) {
    if (item.kind == gear::Kind::Charm) return "charm";
    if (item.kind == gear::Kind::SmokePouch) return "smoke_pouch";
    if (item.kind == gear::Kind::Taken) return "taken";
    return IconOf(gear::SlotOfItem(item));
}

}  // namespace tsv::itemmodel
