// Offline checks for tutorials.txt (src/game/Tutorials.h): the game's tutorial pop-ups (its
// trainers) asked complete before they show. Bout 258: "You can now track new locations with the
// Guiding Wind" and more stopped play after the spirit start.

#include <cstdio>
#include <cstring>
#include <set>
#include <vector>

#include "core/ShippedDefaults.h"
#include "game/Tutorials.h"

using namespace tsv::tutorials;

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

constexpr uint64_t kWindSelector = 0xEFAC184C2D625184ull;  // t_train_windicator_selector
constexpr uint64_t kRetrainStandoff = 0x7AF5D8933B15DB50ull;  // t_retrain_standoff
constexpr uint64_t kNotTrainer = 0x921B30CEA1E78B3Full;     // a mission's id

void Parsing() {
    Check("no file: off", Parse("").mode == Mode::Off && !Parse("").unknown);
    Check("off", Parse("off\n").mode == Mode::Off);
    Check("on", Parse("on").mode == Mode::On);
    Check("ON any case", Parse("  ON \r\n").mode == Mode::On);
    Check("game", Parse("game").mode == Mode::On);
    Check("probe", Parse("probe").mode == Mode::Probe);
    Check("last wins", Parse("on\noff").mode == Mode::Off);
    Check("comment", Parse("off # on").mode == Mode::Off);
    Check("comment line", Parse("# on\non").mode == Mode::On);
    Check("unknown word", Parse("maybe").unknown && Parse("maybe").mode == Mode::Off);
}

void List() {
    Check("149 trainers", sizeof(kTrainers) / sizeof(kTrainers[0]) == 149);
    std::set<uint64_t> ids;
    bool named = true;
    for (const Named& n : kTrainers) {
        ids.insert(n.id);
        named = named && n.id != 0 &&
                (std::strncmp(n.name, "t_train_", 8) == 0 || std::strncmp(n.name, "t_retrain_", 10) == 0);
    }
    Check("ids unique", ids.size() == sizeof(kTrainers) / sizeof(kTrainers[0]));
    Check("every name a trainer's", named);
    Check("the Guiding Wind's", TrainerName(kWindSelector) &&
                                    std::strcmp(TrainerName(kWindSelector), "t_train_windicator_selector") == 0);
    Check("as StoryStamp.h names it", TrainerName(kRetrainStandoff) &&
                                          std::strcmp(TrainerName(kRetrainStandoff), "t_retrain_standoff") == 0);
    Check("not a trainer", TrainerName(kNotTrainer) == nullptr);
}

Row MakeRow(uint32_t word, uint64_t id, int32_t graph, int32_t row, uint64_t mission = 0) {
    Row r;
    r.word = word;
    r.id = id;
    r.graph = graph;
    r.row = row;
    r.mission = mission;
    return r;
}

void Picking() {
    std::vector<uint8_t> asked(100, 0);
    std::vector<Row> rows = {
        MakeRow(1, kWindSelector, 0, 0),                     // loose, none: asked
        MakeRow(2, kRetrainStandoff, 0, 1),                  // loose, running: asked
        MakeRow(3, kTrainers[2].id, 0, kRowComplete),         // shown already
        MakeRow(4, kTrainers[3].id, kGraphComplete, 0),       // complete in the graph
        MakeRow(5, kTrainers[4].id, 3, 0, kNotTrainer),       // a mission's step: left to it
        MakeRow(6, kNotTrainer, 0, 0),                        // not a trainer
        MakeRow(7, kTrainers[5].id, -9, 0),                   // not read
        MakeRow(8, kTrainers[6].id, 0, -9),                   // not read
    };
    std::vector<uint32_t> p = Pick(rows, asked);
    Check("two picked", p.size() == 2);
    Check("the loose ones", p.size() == 2 && p[0] == 1 && p[1] == 2);
    asked[1] = 1;
    p = Pick(rows, asked);
    Check("asked once per graph", p.size() == 1 && p[0] == 2);
    Check("word past the asked list still picked", Pick({MakeRow(500, kWindSelector, 0, 0)}, asked).size() == 1);
    std::vector<Row> many;
    for (uint32_t i = 0; i < 400; ++i) many.push_back(MakeRow(i, kWindSelector, 0, 0));
    Check("at most kMostPerPass", Pick(many, {}).size() == kMostPerPass);
    Check("nothing", Pick({}, asked).empty());
}

void Shipped() {
    bool found = false;
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        if (std::wcscmp(d.file, L"tutorials.txt") == 0) {
            found = true;
            Check("shipped off", Parse(d.text).mode == Mode::Off && !Parse(d.text).unknown);
        }
    }
    Check("shipped", found);
}

void Prologue() {
    // Bout 259: a New game, m_gp_invasion Active: no tutorials yet.
    std::vector<MissionState> fresh = {{0x72FE562F15BBF931ull, 3}, {0x921B30CEA1E78B3Full, 1}, {0, 1}};
    Check("prologue running holds", !PrologueDone(fresh));
    std::vector<MissionState> done = {{0x72FE562F15BBF931ull, 4}, {0x84D36725E9255C7Bull, 4}, {0, 1}};
    Check("prologue complete allows", PrologueDone(done));
    std::vector<MissionState> none = {{0, 1}, {kNotTrainer + 1, 3}};
    Check("no prologue read holds", !PrologueDone(none));
    std::vector<MissionState> partial = {{0x72FE562F15BBF931ull, 4}, {0x84D36725E9255C7Bull, 3}};
    Check("one prologue mission still active holds", !PrologueDone(partial));
}

}  // namespace

int main() {
    Parsing();
    List();
    Picking();
    Shipped();
    Prologue();
    std::printf("tutorials_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
