#pragma once

// Jin's appearance: the head, the body (the Legends heroine), the rig the VR body needs
// (docs/JIN-APPEARANCE.md). Pure: no game or Windows code, tested in
// tests/appearance_selftest.cpp.
//
// appearance.txt (no file: off):
//   probe    read only: once per Jin (and when his rig changes) the log says his rig's joint
//            count, which of the VR body's joints it has by name and where, the session's
//            Legends byte and the Legends gender, the hero model the game would pick, and which
//            head, hair and body groups his model has and shows. Nothing is written.
//
// Nothing else is built yet: the head and body choices are a plan (docs/JIN-APPEARANCE.md 5).
//
// The rig. The VR body (arms, legs, fingers, head, the weapons' joints) addresses Jin's 655
// joints by index. A joint's name is a hash (the game's +0x4E0870: lower case, h * 101 + c),
// one u64 per joint in the rig's table ([def+0x190] -> [+0x18]: count +0x18, hashes +0x20,
// DismemberGame.cpp Rig). kRoles names each joint the mod uses: its index on Jin's rig, its
// hash there, and its index on the Legends heroine's rig (heroine.xpps, 658 joints), as read
// from the player's own packages on 2026-12-10 (docs/JIN-APPEARANCE.md 2.3). -1: she has none.
// Both rigs have the same body: every shared joint of the body sits at the same rest place
// (hips 100.7 cm, hands 71.2 cm out, the same arm and leg lengths); 590 names are shared, 68
// joints are only hers (her face) and 65 only his (his face, arm and leg helpers). So the IK works on her through MapRoles, unchanged.
#include <cstdint>
#include <cstring>
#include <string>

namespace tsv::appearance {

// The game's name hash (+0x4E0870), as Dismember.h GameHash.
inline constexpr uint64_t NameHash(const char* s) {
    uint64_t h = 0;
    for (; *s; ++s) {
        const char c = *s >= 'A' && *s <= 'Z' ? static_cast<char>(*s - 'A' + 'a') : *s;
        h = h * 101 + static_cast<uint8_t>(c);
    }
    return h;
}

inline constexpr uint32_t kJinJoints = 655;      // the grown Jin (HeroRig.h kGrownJoints)
inline constexpr uint32_t kHeroineJoints = 658;  // the Legends heroine (heroine.xpps)
inline constexpr uint32_t kMostJoints = 2048;

struct Role {
    const char* what;
    int16_t jin;      // the joint on Jin's rig (the mod's constants)
    uint64_t hash;    // its name's hash
    int16_t heroine;  // the same name on the heroine's rig, -1 none
};

// The joints the VR body uses, with the file that uses each: the spine and head (HeroRig.h,
// EyeAnchor.h, NearCull.h), the arms (NativeArms.h kArms, BONE-MAP.md), the fingers
// (FingerPose.h kChain from each hand; the thumb's "bone before" is the hand itself), the legs (NativeLegs.h kLegs), the weapons
// (ScabbardDef.h 592/594, the katana and arrow on 637, the bow on 639).
inline constexpr Role kRoles[] = {
    {"root", 0, 0x000000F496EF4DCEULL, 0},  // c_root
    {"hips", 3, 0x000000F4965128FAULL, 2},  // c_hips
    {"spine", 4, 0x0000607F92AC4FC5ULL, 3},  // c_spine
    {"spine1", 5, 0x00261254DDFB78EAULL, 4},  // c_spine1
    {"spine2", 7, 0x00261254DDFB78EBULL, 5},  // c_spine2
    {"chest (spine3)", 10, 0x00261254DDFB78ECULL, 8},  // c_spine3
    {"neck", 12, 0x000000F496AED81BULL, 10},  // c_neck
    {"neck1", 13, 0x0000607F72FB42D8ULL, 11},  // c_neck1
    {"neck2", 14, 0x0000607F72FB42D9ULL, 12},  // c_neck2
    {"neck3", 15, 0x0000607F72FB42DAULL, 13},  // c_neck3
    {"neck4", 16, 0x0000607F72FB42DBULL, 14},  // c_neck4
    {"skull (c_head)", 17, 0x000000F49650839CULL, 15},  // c_head
    {"head", 18, 0xBE10AFB0770F95A0ULL, 16},
    {"L clavicle", 498, 0x75AA64BD09C32BE5ULL, 531},  // l_shoulder
    {"L upper arm", 499, 0x00000002A3C30A8FULL, 532},  // l_arm
    {"L forearm", 505, 0x105F6BA47A774F13ULL, 537},  // l_forearm
    {"L hand", 513, 0x0000010A9C5E9216ULL, 543},  // l_hand
    {"L arm block end", 537, 0x1588204C070D4D12ULL, 565},
    {"R clavicle", 545, 0xD0BBB2810053E883ULL, 570},  // r_shoulder
    {"R upper arm", 546, 0x00000002C8FA0E35ULL, 571},  // r_arm
    {"R forearm", 553, 0x11463EC9E75CDC59ULL, 576},  // r_forearm
    {"R hand", 561, 0x000001194B130294ULL, 582},  // r_hand
    {"R arm block end", 585, 0x694DE269FB4E8C88ULL, 604},
    {"L index base", 516, 0x0AC564891798ABEBULL, 546},
    {"L index 1", 517, 0x0AC564891798ABECULL, 547},
    {"L index 2", 518, 0x0AC564891798ABEDULL, 548},
    {"L index 3", 519, 0x0AC564891798ABEEULL, 549},
    {"L middle base", 521, 0x3FE0ADE6B1098A5EULL, 550},
    {"L middle 1", 522, 0x3FE0ADE6B1098A5FULL, 551},
    {"L middle 2", 523, 0x3FE0ADE6B1098A60ULL, 552},
    {"L middle 3", 524, 0x3FE0ADE6B1098A61ULL, 553},
    {"L little base", 525, 0x0AC5649A1A5B7C66ULL, 554},
    {"L little 1", 526, 0x0AC5649A1A5B7C67ULL, 555},
    {"L little 2", 527, 0x0AC5649A1A5B7C68ULL, 556},
    {"L little 3", 528, 0x0AC5649A1A5B7C69ULL, 557},
    {"L ring base", 530, 0x6A8FE51D74963197ULL, 558},
    {"L ring 1", 531, 0x6A8FE51D74963198ULL, 559},
    {"L ring 2", 532, 0x6A8FE51D74963199ULL, 560},
    {"L ring 3", 533, 0x6A8FE51D7496319AULL, 561},
    {"L thumb 1", 534, 0x0AC564A3DE6399B3ULL, 562},
    {"L thumb 2", 535, 0x0AC564A3DE6399B4ULL, 563},
    {"L thumb 3", 536, 0x0AC564A3DE6399B5ULL, 564},
    {"R index base", 564, 0xDF492A3525049FD9ULL, 585},
    {"R index 1", 565, 0xDF492A3525049FDAULL, 586},
    {"R index 2", 566, 0xDF492A3525049FDBULL, 587},
    {"R index 3", 567, 0xDF492A3525049FDCULL, 588},
    {"R middle base", 569, 0x17DDAAC7FCA0C744ULL, 589},
    {"R middle 1", 570, 0x17DDAAC7FCA0C745ULL, 590},
    {"R middle 2", 571, 0x17DDAAC7FCA0C746ULL, 591},
    {"R middle 3", 572, 0x17DDAAC7FCA0C747ULL, 592},
    {"R little base", 573, 0xDF492A4627C77054ULL, 593},
    {"R little 1", 574, 0xDF492A4627C77055ULL, 594},
    {"R little 2", 575, 0xDF492A4627C77056ULL, 595},
    {"R little 3", 576, 0xDF492A4627C77057ULL, 596},
    {"R ring base", 578, 0x5863936DBBB09BEDULL, 597},
    {"R ring 1", 579, 0x5863936DBBB09BEEULL, 598},
    {"R ring 2", 580, 0x5863936DBBB09BEFULL, 599},
    {"R ring 3", 581, 0x5863936DBBB09BF0ULL, 600},
    {"R thumb 1", 582, 0xDF492A4FEBCF8DA1ULL, 601},
    {"R thumb 2", 583, 0xDF492A4FEBCF8DA2ULL, 602},
    {"R thumb 3", 584, 0xDF492A4FEBCF8DA3ULL, 603},
    {"L hip", 595, 0x0000693002DD0238ULL, 609},  // l_upleg
    {"L knee", 596, 0x00000002A3C4BBBBULL, 610},  // l_leg
    {"L ankle", 597, 0x0000010A9C414F2FULL, 611},  // l_foot
    {"L toe", 598, 0x0000010A9C003DA6ULL, 612},  // l_ball
    {"L ankle block end", 600, 0xF9537FC6407077C2ULL, 614},
    {"L foot helper first", 601, 0xF584D8BC0E34B9B9ULL, -1},
    {"L foot helper last", 604, 0xDFD41A7FF54CA986ULL, -1},
    {"L knee block end", 611, 0x105F7156ABB9FA14ULL, 619},
    {"L leg block end", 615, 0xD255DAD0379535A4ULL, 623},
    {"R hip", 616, 0x00006EFAF00D63EEULL, 624},  // r_upleg
    {"R knee", 617, 0x00000002C8FBBF61ULL, 625},  // r_leg
    {"R ankle", 618, 0x000001194AF5BFADULL, 626},  // r_foot
    {"R toe", 619, 0x000001194AB4AE24ULL, 627},  // r_ball
    {"R ankle block end", 621, 0x4D1941E434B1B738ULL, 629},
    {"R foot helper first", 622, 0x957D86392BAE62AFULL, -1},
    {"R foot helper last", 625, 0xFCF08CDC964C5294ULL, -1},
    {"R knee block end", 632, 0x1146447C189F875AULL, 634},
    {"R leg block end", 636, 0xA6D9A07C45012992ULL, 638},
    {"scabbard (katana stored)", 592, 0x4BA6C49500373ACBULL, 606},
    {"tanto sheath", 594, 0x2B57F27EF7FC4DABULL, 608},
    {"prop 1 (katana drawn, arrow)", 637, 0x0026124D93678D8FULL, 639},  // c_prop_1
    {"prop 2 (bow, spare)", 639, 0x0026124D93678D90ULL, 641},  // c_prop_2
};
inline constexpr int kRoleCount = static_cast<int>(sizeof(kRoles) / sizeof(kRoles[0]));

// The roles that only bound a block of helpers (NativeLegs.h footHelper..footHelperLast): a rig
// without them has no such helpers, and the legs work without.
inline bool Optional(const Role& r) {
    return std::strstr(r.what, "foot helper") != nullptr;
}

// Each role's joint on a rig whose name hashes are `hashes` (count joints): out[role], -1 where
// the rig has no joint of that name. Returns how many roles were found.
inline int MapRoles(const uint64_t* hashes, uint32_t count, int16_t* out) {
    int found = 0;
    for (int r = 0; r < kRoleCount; ++r) {
        out[r] = -1;
        if (!hashes || count == 0 || count > kMostJoints) continue;
        for (uint32_t j = 0; j < count; ++j) {
            if (hashes[j] == kRoles[r].hash) {
                out[r] = static_cast<int16_t>(j);
                ++found;
                break;
            }
        }
    }
    return found;
}

enum class RigKind : uint8_t {
    Jin,       // every role at Jin's own index: the mod's constants apply as they are
    Remapped,  // every needed role found, some elsewhere: the VR body needs the role map
    Partial,   // a needed role is missing: the VR body cannot run on it
};

inline const char* RigKindName(RigKind k) {
    switch (k) {
    case RigKind::Jin: return "Jin's own (the mod's joint numbers apply)";
    case RigKind::Remapped: return "another rig with every joint the VR body needs (by name)";
    case RigKind::Partial: return "another rig missing joints the VR body needs";
    }
    return "?";
}

// `missing`, if given, gets how many needed roles are missing; `moved` how many are elsewhere.
inline RigKind Classify(const int16_t* map, int* missing = nullptr, int* moved = nullptr) {
    int miss = 0, away = 0;
    for (int r = 0; r < kRoleCount; ++r) {
        if (map[r] < 0) {
            miss += Optional(kRoles[r]) ? 0 : 1;
        } else if (map[r] != kRoles[r].jin) {
            ++away;
        }
    }
    if (missing) *missing = miss;
    if (moved) *moved = away;
    if (miss) return RigKind::Partial;
    return away ? RigKind::Remapped : RigKind::Jin;
}

// --- The model's groups the probe looks for (docs/JIN-APPEARANCE.md 1.3) ------------------------
// Jin's head, beard, hairs and body (hero.xpps), and the heroine's head, hairs and Legends
// bodies (heroine.xpps): a group is GameHash("<mesh>_grp").
inline constexpr const char* kGroupNames[] = {
    "hero_head_grp", "hero_hair_beard_grp", "hero_hair_ronin_grp", "hero_hair_sakai_rank1_grp",
    "hero_shimura_rank2_hair_grp", "hero_shimura_rank2_hair_ponytail_grp",
    "hero_kamakura_hair_rank3_grp", "hero_hair_archer_rank2_grp", "hero_hair_archer_rank2_bun_grp",
    "hero_hair_archer_rank3_grp", "hero_hair_monkey_armor_rank1_bun_grp", "hero_body_torso_grp",
    "hero_body_chest_grp", "hero_body_legs_grp", "hero_body_hands_grp", "hero_youngjin_costume_grp",
    "hero_samurai_armor_legends_ash_grp",
    "jpf_01_head_grp", "jpf_01_hair_grp", "jpf_hair_tomoe_grp", "heroine_legends_ash_grp",
    "reiko_body_upper_arms_grp", "samurai_guardian_costume_grp",
};
inline constexpr int kGroupNameCount = static_cast<int>(sizeof(kGroupNames) / sizeof(kGroupNames[0]));

// --- The hero model the game picks (docs/JIN-APPEARANCE.md 1.2) ---------------------------------
// +0x79C140: in a Legends session (+0x59A960: the byte +0x1D865F8 is 1) the Legends gender
// ([+0x1CF52B0 + 0x2814], -1 the default; +0x522CF0) picks "heroine" for 1 and "hero" otherwise
// (+0x8EF910), if that package's hero is registered (+0x79C280); else the world's own choice
// (+0x6CBDA0, very likely the flashback's "young_hero") or the default name.
inline constexpr uint64_t kHeroPackage = NameHash("hero");            // 0x672E5CE
inline constexpr uint64_t kHeroinePackage = NameHash("heroine");      // 0x656200C58322
inline constexpr uint64_t kYoungHeroPackage = NameHash("young_hero"); // 0x3D62DE5AC49FCA6B

inline const char* PickedModel(int legendsByte, int32_t gender) {
    if (legendsByte != 1) return "hero (not a Legends session: the world's choice, else hero)";
    return gender == 1 ? "heroine (a Legends session, gender 1)" : "hero (a Legends session, gender not 1)";
}

// --- appearance.txt ------------------------------------------------------------------------------
struct Config {
    bool on = false;     // the file is there
    bool probe = false;  // `probe`
    int unknown = 0;     // words not known
};

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    if (!exists) return c;
    c.on = true;
    size_t at = 0;
    bool comment = false;
    std::string word;
    const auto take = [&c](const std::string& w) {
        if (w.empty()) return;
        std::string lower = w;
        for (char& ch : lower) ch = ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
        if (lower == "probe") {
            c.probe = true;
        } else {
            ++c.unknown;
        }
    };
    for (; at <= text.size(); ++at) {
        const char ch = at < text.size() ? text[at] : '\n';
        if (ch == '\n') comment = false;
        if (ch == '#') comment = true;
        if (comment || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            take(word);
            word.clear();
            continue;
        }
        word += ch;
    }
    return c;
}

}  // namespace tsv::appearance
