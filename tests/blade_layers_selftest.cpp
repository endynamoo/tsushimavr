// Offline checks for what the drawn katana's rays stop at (BladeLayers.h, blade_layers.txt,
// docs/BLADE-TREES.md). Run:
//   build\bin\blade_layers_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/BladeLayers.h"
#include "game/ContactSparks.h"
#include "game/PropKind.h"

using namespace tsv::bladelayers;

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

// Flags measured on 2026-11-30 and in bouts 21 to 124 (RE-NOTES.md, SURFACES-PLAN.md).
constexpr uint32_t kWall = 0x3B, kRock = 0x83B, kTrunk = 0x103B, kGrassBush = 0x200,
                   kWater = 0x4, kLeaves = 0x420, kLeavesHand = 0x520, kLeaves428 = 0x428,
                   kGroundOnly = 0x1, kBody = 0x101;
constexpr int kUnspecified = 0, kLeavesSurface = 1, kStone = 2, kWaterSurface = 6, kWood = 7,
              kBodySurface = 8, kGrassSurface = 10, kFabric = 13, kStraw = 20;

void TestSecondKeeps() {
    const Rule blade = RuleOf(Layers());
    const Rule hands{};
    Check("keeps: what the first ray has is not asked again",
          !SecondKeeps(kWall, kSolid, blade) && !SecondKeeps(kRock, kSolid, blade) &&
              !SecondKeeps(kTrunk, kSolid, blade));
    Check("keeps: grass, bushes and water never",
          !SecondKeeps(kGrassBush, kSolid, blade) && !SecondKeeps(kWater, kSolid, blade) &&
              !SecondKeeps(kGrassBush, kSolid, hands) && !SecondKeeps(kWater, kSolid, hands));
    Check("keeps: leaves never for the blade",
          !SecondKeeps(kLeaves, kSolid, blade) && !SecondKeeps(kLeavesHand, kSolid, blade) &&
              !SecondKeeps(kLeaves428, kSolid, blade));
    Check("keeps: the hands as before (leaves asked, gone through by their surface)",
          SecondKeeps(kLeaves, kSolid, hands) && SecondKeeps(kGroundOnly, kSolid, hands));
    Check("keeps: a tree with only the ground's flag", SecondKeeps(kGroundOnly, kSolid, blade));
    Check("keeps: flags 0", SecondKeeps(0, kSolid, blade));
    Check("keeps: another first-ray mask",
          !SecondKeeps(kGroundOnly, 0x1, blade) && SecondKeeps(0x8, 0x1, blade));
}

void TestSecondStops() {
    const Rule blade = RuleOf(Layers());
    const Rule hands{};
    // The owner's tree (2026-12-04): no 0x2, so the second ray. Unspecified went through.
    Check("stops: a tree with 0x1 only and Unspecified now stops the blade",
          SecondStops(kUnspecified, kGroundOnly, blade) == Stop::Flag);
    Check("stops: ...but not the hands (as before)",
          SecondStops(kUnspecified, kGroundOnly, hands) == Stop::Through);
    Check("stops: a tree with 0x1 only and Wood, by its surface",
          SecondStops(kWood, kGroundOnly, blade) == Stop::Hard &&
              SecondStops(kWood, kGroundOnly, hands) == Stop::Hard);
    Check("stops: rock and tree flags without 0x2",
          SecondStops(kUnspecified, 0x800, blade) == Stop::Flag &&
              SecondStops(kUnspecified, 0x1000, blade) == Stop::Flag);
    Check("stops: hard surfaces whatever the flags",
          SecondStops(kStone, 0, blade) == Stop::Hard && SecondStops(kStone, -1, blade) == Stop::Hard);
    Check("stops: flags 0 Unspecified goes through (an invisible wall may be that)",
          SecondStops(kUnspecified, 0, blade) == Stop::Through);
    Check("stops: flags not known go through unless hard",
          SecondStops(kUnspecified, -1, blade) == Stop::Through);
    Check("stops: soft surfaces go through even with 0x1",
          SecondStops(kLeavesSurface, kGroundOnly, blade) == Stop::Through &&
              SecondStops(kWaterSurface, kGroundOnly, blade) == Stop::Through &&
              SecondStops(kBodySurface, kBody, blade) == Stop::Through &&
              SecondStops(kGrassSurface, kGroundOnly, blade) == Stop::Through &&
              SecondStops(kFabric, kGroundOnly, blade) == Stop::Through);
    Check("stops: straw (thatch, hay) with 0x1 does", SecondStops(kStraw, kGroundOnly, blade) == Stop::Flag);
    Check("stops: a surface not known never by a flag", SecondStops(-1, kGroundOnly, blade) == Stop::Through);
    Rule none = blade;
    none.extra = 0;
    Check("stops: extra 0 is as before", SecondStops(kUnspecified, kGroundOnly, none) == Stop::Through &&
                                             SecondStops(kWood, kGroundOnly, none) == Stop::Hard);
    for (int surface = -1; surface < 32; ++surface) {
        Check("stops: the same hard materials as the sparks",
              HardSurface(surface) == tsv::contactsparks::Hard(surface));
    }
}

void TestParse() {
    int bad = -1;
    Layers l = Parse("", &bad);
    Check("parse: empty is the defaults", bad == 0 && l.solid == 0 && l.extra == kExtra &&
                                              l.skip == kSkip && l.soft == kSoft && l.probe);
    l = Parse("# what stops the blade\r\nsolid 0x3\r\nextra 0x1000  # trees only\r\nskip 516\r\n"
              "soft 1 6\r\nprobe off\r\n",
              &bad);
    Check("parse: every key", bad == 0 && l.solid == 0x3 && l.extra == 0x1000 && l.skip == 516 &&
                                  l.soft == (Bit(1) | Bit(6)) && !l.probe);
    l = Parse("extra\nskip zz\nsoft 1 40\nprobe maybe\ncolour red\nextra 0x1\n", &bad);
    Check("parse: bad lines counted and left as they were",
          bad == 5 && l.extra == 0x1 && l.skip == kSkip && l.soft == kSoft && l.probe);
    l = Parse("extra 0\n", &bad);
    Check("parse: extra 0 (as before)", bad == 0 && l.extra == 0);
    l = Parse("soft\n", &bad);
    Check("parse: soft with nothing makes nothing soft", bad == 0 && l.soft == 0);
    Check("parse: defaults leave out grass, water and leaves",
          (kSkip & 0x200) && (kSkip & 0x4) && (kSkip & 0x400) && !(kExtra & 0x2));
    // His armour for the held blades' stop at him (SwordBody.h Armour).
    namespace sb = tsv::swordbody;
    l = Parse("", &bad);
    Check("parse: armour on by default", l.armour.on && l.armour.Pad(sb::kRegionChest) > 0.0f &&
                                             l.armour.Pad(sb::kRegionShoulder) > 0.0f);
    l = Parse("body armour off\nbody_pad shoulder 8\nbody_pad skirt 6.5 # plates\n", &bad);
    Check("parse: body armour off, pads kept", bad == 0 && !l.armour.on && l.armour.pad[sb::kRegionShoulder] == 8.0f &&
                                                    l.armour.pad[sb::kRegionSkirt] == 6.5f &&
                                                    l.armour.Pad(sb::kRegionShoulder) == 0.0f);
    l = Parse("body armor on\nbody_pad all 2\nbody_pad chest 4\n", &bad);
    bool two = true;
    for (int r = 0; r < sb::kRegions; ++r) {
        two = two && l.armour.pad[r] == (r == sb::kRegionChest ? 4.0f : 2.0f);
    }
    Check("parse: all, then one", bad == 0 && l.armour.on && two);
    l = Parse("body armour\nbody_pad hat 3\nbody_pad chest -1\nbody_pad chest 31\nbody_pad chest 3cm\n"
              "body_pad chest\nbody clothes on\n",
              &bad);
    Check("parse: bad body lines counted, defaults kept",
          bad == 7 && l.armour.on && sb::Same(l.armour, sb::Armour()));
    char text[256];
    ArmourText(sb::Armour(), text, sizeof(text));
    Check("parse: armour text", std::strstr(text, "chest 3.0") && std::strstr(text, "shoulder 5.0"));
    ArmourText(sb::Armour::Bare(), text, sizeof(text));
    Check("parse: armour text off", std::strstr(text, "off") != nullptr);
}

void TestLog() {
    Seen seen;
    Check("seen: first time", seen.First(0x100));
    Check("seen: not twice", !seen.First(0x100));
    Check("seen: 0 never", !seen.First(0));
    for (uintptr_t e = 1; e <= Seen::kSize; ++e) {
        seen.First(0x1000 + e);
    }
    Check("seen: pushed out after kSize others", seen.First(0x100));
    Limit limit(2, 1000);
    Check("limit: two in a second", limit.Allow(5000) && limit.Allow(5100) && !limit.Allow(5200));
    Check("limit: again after the second", limit.Allow(6001) && limit.TakeDropped() == 1);
    Check("census: a fast tip that met nothing", WantCensus(200.0f, false, 10000, 0));
    Check("census: not slow", !WantCensus(100.0f, false, 10000, 0));
    Check("census: not when it hit", !WantCensus(400.0f, true, 10000, 0));
    Check("census: not too often", !WantCensus(400.0f, false, 10200, 10000) &&
                                       WantCensus(400.0f, false, 10500, 10000));
    char text[24];
    FlagText(0x103B, text, sizeof(text));
    Check("flags: hex", std::string(text) == "0x103B");
    FlagText(-1, text, sizeof(text));
    Check("flags: not known", std::string(text) == "?");
}

void TestProps() {
    using namespace tsv::propkind;
    const uint8_t breakable[] = {0xB8, 0x22, 0x00, 0x00, 0x00, 0xC3};
    const uint8_t person[] = {0xB8, 0x0E, 0x00, 0x00, 0x00, 0xC3};
    const uint8_t basic[] = {0x33, 0xC0, 0xC3, 0xCC, 0xCC, 0xCC};
    const uint8_t other[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57};
    const uint8_t huge[] = {0xB8, 0x00, 0x00, 0x01, 0x00, 0xC3};
    Check("props: getter of a breakable", TypeFromGetter(breakable) == kBreakable);
    Check("props: getter of a person", TypeFromGetter(person) == 14);
    Check("props: xor getter is 0", TypeFromGetter(basic) == 0);
    Check("props: not a getter", TypeFromGetter(other) == -1 && TypeFromGetter(nullptr) == -1);
    Check("props: no such type", TypeFromGetter(huge) == -1);
    Check("props: breakables and their pieces only",
          Breakable(34) && Breakable(35) && !Breakable(14) && !Breakable(22) && !Breakable(37) &&
              !Breakable(-1) && !Breakable(12));
    Check("props: names", std::string(Name(34)) == "CBreakable" && std::string(Name(14)) == "CStep" &&
                              std::string(Name(-1)) == "not known" && std::string(Name(999)) == "other");
    SwingHits hits;
    Check("props: once a swing", hits.First(1, 0xA0) && !hits.First(1, 0xA0) && hits.First(1, 0xB0));
    Check("props: again next swing", hits.First(2, 0xA0));
    Check("props: never 0", !hits.First(2, 0));
    Check("props: a push stops at them, a cut goes through",
          StopsAtBreakable(100.0f, true) && !StopsAtBreakable(400.0f, true) &&
              StopsAtBreakable(-1.0f, true) && StopsAtBreakable(900.0f, false));
    Rule rule = RuleOf(Layers());
    Check("props: the rule passes props only when asked", !rule.passProps);
}

}  // namespace

int main() {
    TestProps();
    TestSecondKeeps();
    TestSecondStops();
    TestParse();
    TestLog();
    std::printf("blade_layers_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
