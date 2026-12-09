// Offline checks for battlefield dead's read-only probe (src/game/BattlefieldDead.h):
// battlefield.txt's words, the catalogue of the game's names of the dead (its hashes as the
// game's data holds them), the dead encounters, and the lines.
//
//   build\bin\battlefield_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "core/ShippedDefaults.h"
#include "game/BattlefieldDead.h"

using namespace tsv::battlefield;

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

bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

void TestFile() {
    int bad = -1;
    Settings s = Parse("probe", false, &bad);
    Check("file: no file is off", !s.on && !s.Probe() && bad == 0);
    s = Parse("", true, &bad);
    Check("file: an empty file is on, with no probe", s.on && !s.Probe() && bad == 0);
    s = Parse("PROBE\n", true, &bad);
    Check("file: probe, case-blind", s.Probe() && bad == 0);
    Check("file: the defaults", s.radiusM == 40.0f && s.everyS == 15 && s.lines == 150);
    s = Parse("probe off", true, &bad);
    Check("file: off", !s.on && !s.Probe() && bad == 0);
    s = Parse("probe radius 80 every 0 lines 500 # the beach", true, &bad);
    Check("file: numbers", s.Probe() && s.radiusM == 80.0f && s.everyS == 0 && s.lines == 500 && bad == 0);
    s = Parse("probe radius 1 every 1 lines 5", true, &bad);
    Check("file: out of range keeps the defaults", s.radiusM == 40.0f && s.everyS == 15 && s.lines == 150 && bad == 3);
    s = Parse("probe radius", true, &bad);
    Check("file: a word with no number", s.Probe() && s.radiusM == 40.0f && bad == 1);
    s = Parse("probe radius x density 3", true, &bad);
    Check("file: words not understood (density is not built yet)", s.Probe() && bad == 3);
    s = Parse("# probe\n", true, &bad);
    Check("file: a comment", !s.Probe() && bad == 0);
}

void TestCatalogue() {
    Check("catalogue: 117 corpse props", kCorpseCount == 117);
    Check("catalogue: three names each, and the others", Catalogue().size() == static_cast<size_t>(kCorpseCount * 3 + kOtherCount));
    std::set<uint64_t> hashes;
    for (const Entry& e : Catalogue()) hashes.insert(e.hash);
    Check("catalogue: no two names share a hash", hashes.size() == Catalogue().size());
    // As the game's packages hold them (core_common.sprig, 2026-12-09).
    const Entry* e = Find(0x96650A7BB0CECBB8ull);
    Check("catalogue: corpse_samurai_a_face_up_b by its hash",
          e && e->corpse && e->form == Form::Prefab && FullName(*e) == "corpse_samurai_a_face_up_b");
    e = Find(0xAC5929A4341A44B0ull);
    Check("catalogue: a hanging body's mesh", e && e->form == Form::Anim &&
                                                  FullName(*e) == "corpse_ped_male_a_hanging_feet_anim");
    e = Find(0x6264F9Bull);
    Check("catalogue: crow", e && !e->corpse && FullName(*e) == "crow");
    Check("catalogue: 0 and unknown hashes", !Find(0) && !Find(0x1234));
    Check("catalogue: who", std::strcmp(Who("samurai_b_impaled_b"), "samurai") == 0 &&
                                std::strcmp(Who("ped_female_burned_face_up_a"), "villager") == 0 &&
                                std::strcmp(Who("mongol_range_face_up_a"), "mongol") == 0);
    Check("catalogue: pose", std::strcmp(Pose("samurai_b_impaled_b"), "impaled") == 0 &&
                                 std::strcmp(Pose("ped_male_a_hanging_neck"), "hanging") == 0 &&
                                 std::strcmp(Pose("samurai_b_standing_bound"), "bound") == 0 &&
                                 std::strcmp(Pose("ped_male_b_poisoned_side"), "lying") == 0 &&
                                 std::strcmp(Pose("mongol_melee_sitting_knees"), "sitting") == 0);
    Check("catalogue: counts by who", CountWho("samurai") == 22 && CountWho("mongol") == 14 &&
                                          CountWho("bandit") == 15 && CountWho("ronin") == 3 &&
                                          CountWho("villager") == 63);
}

void TestDead() {
    Check("dead: JapaneseDead (2)", DeadPool(1u << 2));
    Check("dead: MongolDead, BanditDead, RoninDead", DeadPool(1u << 6) && DeadPool(1u << 10) && DeadPool(1u << 14));
    Check("dead: Japanese and MongolOnly are not", !DeadPool((1u << 0) | (1u << 3)));
}

void TestLines() {
    const float jin[3] = {0, 0, 0}, at[3] = {300, 400, -100};
    const Where w = From(jin, at);
    Check("where: 5 m, -1 m", w.distM > 4.99f && w.distM < 5.01f && w.upM < -0.99f && w.upM > -1.01f);
    std::vector<Seen> seen(3);
    seen[0].classId = 0x30;
    seen[0].className = "CSo";
    seen[0].prefabHash = 0x96650A7BB0CECBB8ull;
    seen[0].match = "corpse_samurai_a_face_up_b";
    seen[0].matchIsPrefab = true;
    seen[0].where.distM = 9.0f;
    seen[1] = seen[0];
    seen[1].where.distM = 3.0f;
    seen[2].classId = 0xE;
    seen[2].life = 3;
    seen[2].where.distM = 6.0f;
    const std::string line = SeenLine(seen[0]);
    Check("line: a corpse prop", Has(line, "class 0x30 CSo") && Has(line, "96650A7BB0CECBB8") &&
                                     Has(line, "IS corpse_samurai_a_face_up_b [CORPSE]"));
    Check("line: a dead person", Has(SeenLine(seen[2]), "DEAD person") && Has(SeenLine(seen[2]), "prefab -"));
    const std::vector<Group> g = GroupSeen(seen);
    Check("groups: the corpse first, counted", g.size() == 2 && g[0].count == 2 && g[0].nearestM == 3.0f &&
                                                  Has(GroupLine(g[0]), "2 x class 0x30 CSo"));
    Check("groups: the dead counted", g.size() == 2 && g[1].dead == 1 && Has(GroupLine(g[1]), "1 dead"));
    size_t cut = 9;
    std::vector<Seen> few = seen;
    Nearest(few, 2, &cut);
    Check("nearest: sorted and cut", few.size() == 2 && cut == 1 && few[0].where.distM == 3.0f);
    const char raw[] = "CCorpseMarker\0junk";
    Check("class name: read", ClassName(raw, sizeof(raw)) == "CCorpseMarker");
    const char odd[] = "C\x01x";
    Check("class name: not text", ClassName(odd, sizeof(odd)).empty());
}

void TestStepA() {
    int bad = -1;
    Settings s = Parse("", true, &bad);
    Check("dead: on with the file, at its defaults", s.Dead() && s.deadSpacingM == 30.0f && s.deadCap == 16 && bad == 0);
    Check("dead: no file, no dead", !Parse("", false, &bad).Dead());
    Check("dead: off", !Parse("off", true, &bad).Dead());
    s = Parse("nodead probe", true, &bad);
    Check("dead: nodead keeps the game's, the probe runs", !s.Dead() && s.Probe() && bad == 0);
    s = Parse("dead_spacing 50 DEAD_CAP 24", true, &bad);
    Check("dead: the words", s.Dead() && s.deadSpacingM == 50.0f && s.deadCap == 24 && bad == 0);
    s = Parse("dead_spacing 5 dead_cap 64 dead_cap 2.5", true, &bad);
    Check("dead: out of range keeps the defaults", s.deadSpacingM == 30.0f && s.deadCap == 16 && bad == 3);
    s = Parse(kShippedText, true, &bad);
    Check("dead: the shipped text", s.Dead() && !s.Probe() && s.deadSpacingM == 30.0f && s.deadCap == 16 && bad == 0);
    bool shipped = false;
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        if (std::wcscmp(d.file, L"battlefield.txt") == 0) shipped = std::strcmp(d.text, kShippedText) == 0;
    }
    Check("dead: shipped on (ShippedDefaults.h), the same text", shipped);

    const uint32_t jdead = 1u << 2, mdead = 1u << 6, japanese = 1u << 0;
    Check("dead: all dead", AllDead(jdead) && AllDead(jdead | mdead) && !AllDead(0) && !AllDead(jdead | japanese));

    // The constructor: only the JapaneseDead pool, by its name; never fewer than the game's.
    Check("ctor: the dead pool gets dead_cap", ConstructorCount(kJapaneseDeadPoolName, 2, 16) == 16);
    Check("ctor: never fewer than the game's", ConstructorCount(kJapaneseDeadPoolName, 20, 16) == 20);
    Check("ctor: another pool is not ours", ConstructorCount(0x1234, 2, 16) == -1);
    Check("ctor: step A off", ConstructorCount(kJapaneseDeadPoolName, 2, 0) == -1);
    Check("ctor: no limit and nonsense", ConstructorCount(kJapaneseDeadPoolName, INT32_MAX, 16) == -1 &&
                                             ConstructorCount(kJapaneseDeadPoolName, 0, 16) == -1);
    Check("ctor: at most 32", ConstructorCount(kJapaneseDeadPoolName, 2, 500) == 32);

    // The pool, every 2 s: the game's pool 0 (spacing 15000 cm, cap 2, 16 slots made).
    DeadPlan p = PlanDeadPool(jdead, 15000.0f, 2, 16, 30.0f, 16);
    Check("plan: spacing 30 m, cap 16", p.spacing && p.spacingCm == 3000.0f && p.cap && p.capValue == 16);
    p = PlanDeadPool(jdead, 3000.0f, 16, 16, 30.0f, 16);
    Check("plan: done already, nothing written", !p.spacing && !p.cap);
    p = PlanDeadPool(jdead, 15000.0f, 8, 8, 30.0f, 16);
    Check("plan: the cap never past the slots (8 made)", !p.cap && p.spacing);
    p = PlanDeadPool(jdead, 15000.0f, 96, 96, 30.0f, 16);
    Check("plan: more_enemies' x12 brought to dead_cap", p.cap && p.capValue == 16);
    p = PlanDeadPool(japanese, 15000.0f, 2, 16, 30.0f, 16);
    Check("plan: a pool of the living is never touched", !p.spacing && !p.cap);
    p = PlanDeadPool(jdead | japanese, 15000.0f, 2, 16, 30.0f, 16);
    Check("plan: a mixed pool is never touched", !p.spacing && !p.cap);
    p = PlanDeadPool(jdead, NAN, -1, 0, 30.0f, 16);
    Check("plan: nonsense reads change nothing", !p.spacing && !p.cap);
    p = PlanDeadPool(jdead, 3000.0f, 16, 16, 150.0f, 16);
    Check("plan: the word raised back to the game's 150 m", p.spacing && p.spacingCm == 15000.0f);

    const std::string line = DeadStatusLine(0, 3, 16, 3000.0f, {141.0f, 128.2f, 135.0f});
    Check("status: live, cap, spacing, distances sorted",
          Has(line, "dead pool 0: live 3 of 16, spacing 30 m: 128 m, 135 m, 141 m"));
    Check("status: none live", DeadStatusLine(0, 0, 16, 3000.0f, {}) == "dead pool 0: live 0 of 16, spacing 30 m");
}

}  // namespace

int main() {
    TestFile();
    TestCatalogue();
    TestDead();
    TestLines();
    TestStepA();
    std::printf("battlefield_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
