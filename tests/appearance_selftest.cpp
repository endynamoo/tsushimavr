// Offline checks for Jin's appearance (src/game/Appearance.h): the VR body's joints by name on
// Jin's rig and the Legends heroine's, appearance.txt's words. docs/JIN-APPEARANCE.md.
//
//   build\bin\appearance_selftest.exe

#include <cstdio>
#include <vector>

#include "game/Appearance.h"

using namespace tsv;
using namespace tsv::appearance;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// A rig of `count` joints with each role's hash at `index(role)`, the rest filler names.
template <typename F>
std::vector<uint64_t> Rig(uint32_t count, F index) {
    std::vector<uint64_t> h(count);
    for (uint32_t j = 0; j < count; ++j) h[j] = 0x1000000000000000ULL + j;  // not a role's
    for (int r = 0; r < kRoleCount; ++r) {
        const int at = index(kRoles[r]);
        if (at >= 0 && static_cast<uint32_t>(at) < count) h[at] = kRoles[r].hash;
    }
    return h;
}

}  // namespace

int main() {
    // The names the mod already uses.
    Check("hash: c_head (Dismember.h 0xF49650839C)", NameHash("c_head") == 0xF49650839CULL);
    Check("hash: c_hips", NameHash("c_hips") == 0xF4965128FAULL);
    Check("hash: hero", kHeroPackage == 0x672E5CEULL);
    Check("hash: heroine", kHeroinePackage == 0x656200C58322ULL);
    Check("hash: young_hero", kYoungHeroPackage == 0x3D62DE5AC49FCA6BULL);

    // The table agrees with the mod's constants and the names read from the packages.
    bool names = true;
    for (const Role& r : kRoles) {
        if (r.jin == 17) names = names && r.hash == NameHash("c_head");
        if (r.jin == 3) names = names && r.hash == NameHash("c_hips");
        if (r.jin == 513) names = names && r.hash == NameHash("l_hand");
        if (r.jin == 561) names = names && r.hash == NameHash("r_hand");
        if (r.jin == 499) names = names && r.hash == NameHash("l_arm");
        if (r.jin == 505) names = names && r.hash == NameHash("l_forearm");
        if (r.jin == 595) names = names && r.hash == NameHash("l_upleg");
        if (r.jin == 637) names = names && r.hash == NameHash("c_prop_1");
        if (r.jin == 639) names = names && r.hash == NameHash("c_prop_2");
    }
    Check("table: the named joints' hashes", names);
    bool unique = true;
    for (int a = 0; a < kRoleCount; ++a)
        for (int b = a + 1; b < kRoleCount; ++b)
            unique = unique && kRoles[a].hash != kRoles[b].hash && kRoles[a].jin != kRoles[b].jin;
    Check("table: each role its own joint and name", unique);
    int optional = 0, heroineMissing = 0;
    for (const Role& r : kRoles) {
        optional += Optional(r) ? 1 : 0;
        heroineMissing += r.heroine < 0 ? 1 : 0;
    }
    Check("table: four optional foot-helper bounds", optional == 4);
    Check("table: the heroine lacks only those four", heroineMissing == 4);

    int16_t map[kRoleCount];

    // Jin's rig: every role where the mod's constants say.
    const std::vector<uint64_t> jin = Rig(kJinJoints, [](const Role& r) { return r.jin; });
    Check("jin: all roles found", MapRoles(jin.data(), kJinJoints, map) == kRoleCount);
    int missing = -1, moved = -1;
    Check("jin: his own rig", Classify(map, &missing, &moved) == RigKind::Jin && missing == 0 &&
                                  moved == 0);

    // The heroine's rig: every needed role found, most elsewhere.
    const std::vector<uint64_t> her = Rig(kHeroineJoints, [](const Role& r) { return r.heroine; });
    Check("heroine: all but the four helpers found",
          MapRoles(her.data(), kHeroineJoints, map) == kRoleCount - 4);
    Check("heroine: remapped", Classify(map, &missing, &moved) == RigKind::Remapped && missing == 0 &&
                                   moved > 60);
    bool spots = true;
    for (int r = 0; r < kRoleCount; ++r) {
        if (kRoles[r].jin == 17) spots = spots && map[r] == 15;    // c_head
        if (kRoles[r].jin == 3) spots = spots && map[r] == 2;      // c_hips
        if (kRoles[r].jin == 513) spots = spots && map[r] == 543;  // l_hand
        if (kRoles[r].jin == 561) spots = spots && map[r] == 582;  // r_hand
        if (kRoles[r].jin == 637) spots = spots && map[r] == 639;  // c_prop_1
        if (kRoles[r].jin == 0) spots = spots && map[r] == 0;      // c_root
    }
    Check("heroine: the head, hips, hands, prop and root where read", spots);
    // Her fingers: the middle finger's base is the hand + 7 (Jin's + 8): FingerPose's fixed
    // offsets from the hand would be wrong on her, the role map is not.
    bool fingers = true;
    for (int r = 0; r < kRoleCount; ++r) {
        if (kRoles[r].jin == 513 + 8) fingers = fingers && map[r] == 543 + 7;
        if (kRoles[r].jin == 513 + 3) fingers = fingers && map[r] == 543 + 3;
    }
    Check("heroine: finger offsets differ from Jin's", fingers);

    // A rig missing the hand: not usable.
    const std::vector<uint64_t> partial = Rig(kJinJoints, [](const Role& r) {
        return r.jin == 513 ? -1 : static_cast<int>(r.jin);
    });
    MapRoles(partial.data(), kJinJoints, map);
    Check("partial: a hand missing", Classify(map, &missing) == RigKind::Partial && missing == 1);
    Check("map: no table", MapRoles(nullptr, 655, map) == 0 && map[0] == -1);
    Check("map: too many joints", MapRoles(jin.data(), kMostJoints + 1, map) == 0);

    // The hero model the game picks.
    Check("pick: story", std::strstr(PickedModel(0, 1), "not a Legends") != nullptr);
    Check("pick: Legends, female", std::strstr(PickedModel(1, 1), "heroine") == PickedModel(1, 1));
    Check("pick: Legends, default", std::strstr(PickedModel(1, -1), "hero (") == PickedModel(1, -1));

    // appearance.txt.
    Config c = Parse(false, "probe");
    Check("file: none is off", !c.on && !c.probe);
    c = Parse(true, "");
    Check("file: empty is on, no probe", c.on && !c.probe && c.unknown == 0);
    c = Parse(true, "  PROBE  # the rig\n");
    Check("file: probe", c.on && c.probe && c.unknown == 0);
    c = Parse(true, "# probe\nbody heroine\n");
    Check("file: a comment, unknown words", c.on && !c.probe && c.unknown == 2);

    std::printf("appearance_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
