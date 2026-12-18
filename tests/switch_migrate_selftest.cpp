#include <algorithm>
// Offline checks for the switch-file migration (src/core/SwitchMigrate.h): an exact old shipped
// default replaced by today's, tuned values kept with today's new words added, the player's own
// text left alone, a file set aside as .off left alone, the backups, the ledger, save.txt, and
// that today's shipped texts are all in the generated history (src/core/ShippedHistory.h).

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ShippedDefaults.h"
#include "core/ShippedHistory.h"
#include "core/SwitchMigrate.h"
#include "game/HandSigns.h"
#include "game/JutsuArts.h"

namespace mg = tsv::migrate;
namespace sh = tsv::shipped;
namespace hs = tsv::handsigns;
namespace fs = std::filesystem;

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

const char* kOniOld = "groups 2\nsize 3\nevery 45\nnear 40\nfar 150\n";
const char* kOniNow = "groups 1\nsize 3\nevery 900\nnear 40\nfar 150\nmasks\n";

std::string Today(const char* file) {
    for (const sh::Default& d : sh::All()) {
        if (sh::Narrow(d.file) == file) return d.text;
    }
    return "<none>";
}

void TestDecide() {
    const std::vector<std::string> past = {kOniOld, kOniNow, "groups 4\nsize 6\nevery 45\nnear 40\nfar 150\n"};
    // The owner's oni.txt of 2026-12-15: exactly the 2026-12-10 default.
    mg::Result r = mg::Decide(kOniOld, kOniNow, past);
    Check("exact old default: replaced", r.outcome == mg::Outcome::Replaced && r.text == kOniNow);
    r = mg::Decide("groups 2\r\nsize 3\r\n  every 45 \r\n\r\nnear 40\r\nfar 150", kOniNow, past);
    Check("exact old default with CRLF and spaces: replaced", r.outcome == mg::Outcome::Replaced);
    r = mg::Decide(kOniNow, kOniNow, past);
    Check("today's text: current", r.outcome == mg::Outcome::Current);
    // Tuned values: kept, `masks` added.
    r = mg::Decide("groups 3\nsize 5\nevery 45\nnear 40\nfar 200\n", kOniNow, past);
    Check("tuned values: merged", r.outcome == mg::Outcome::Merged);
    Check("tuned values: the player's values kept, masks added",
          r.text == "groups 3\nsize 5\nevery 45\nnear 40\nfar 200\nmasks\n" && r.added.size() == 1 && r.added[0] == "masks");
    r = mg::Decide("far 200\ngroups 3\nsize 5\nevery 45\nnear 40", kOniNow, past);
    Check("tuned values, other order, no last newline: merged",
          r.outcome == mg::Outcome::Merged && r.text == "far 200\ngroups 3\nsize 5\nevery 45\nnear 40\nmasks\n");
    r = mg::Decide("groups 3\nsize 5\nevery 45\nnear 40\nfar 200\nmasks\n", kOniNow, past);
    Check("tuned values with today's words: tuned, left alone", r.outcome == mg::Outcome::Tuned);
    // The player's own: a word added or taken away.
    r = mg::Decide("groups 3\nsize 5\n", kOniNow, past);
    Check("words taken away: custom", r.outcome == mg::Outcome::Custom);
    r = mg::Decide("groups 2\nsize 3\nevery 45\nnear 40\nfar 150\nmine 7\n", kOniNow, past);
    Check("a word of the player's: custom", r.outcome == mg::Outcome::Custom);
    r = mg::Decide("on\n", "", {"off\n"});
    Check("on for off: custom (a word, not a value)", r.outcome == mg::Outcome::Custom);
    // An empty shipped text, a player's empty file (empty is on with the defaults).
    r = mg::Decide("", "vr on\nyard on\n", {"\n", "vr on\n"});
    Check("empty old default: replaced", r.outcome == mg::Outcome::Replaced && r.text == "vr on\nyard on\n");
    r = mg::Decide("vr off\n", "vr on\nyard on\n", {"\n", "vr on\n"});
    Check("a value changed: today's new word added",
          r.outcome == mg::Outcome::Merged && r.text == "vr off\nyard on\n");
    // A line that starts with numbers is a value by its place.
    r = mg::Decide("40 20 10 size 3 garrison 3\n", "48 24 12 size 3 garrison 3 person 0\n",
                   {"48 24 12 size 3 garrison 3\n"});
    Check("numbers by place: tuned, left alone", r.outcome == mg::Outcome::Tuned);
    // Repeated first words: the spell's name is the word (hand_signs.txt, the owner's case).
    std::string seven = hs::kBetaSeven;
    const size_t at = seven.find("menutap 1");
    seven.replace(at, 9, "menutap 0.2");
    // 2026-12-17: the onryō's arts took the Legends copies' signs (Onibi starts with Chi-Homura's), so
    // the spells are not added to the file: the file gets the new words, and its untouched spells are
    // read as today's table, the player's values kept.
    const mg::Fits signs = tsv::jutsu::SignLineFits;
    r = mg::Decide(seven, hs::kBetaTable, {hs::kBetaSeven, hs::kBetaTable}, signs);
    Check("hand_signs: a tuned seven-spell table gets the new words, no spell",
          r.outcome == mg::Outcome::Merged &&
              r.added == std::vector<std::string>{"timeout 2.7", "purity 47", "settle 0.1"});
    Check("hand_signs: every line of the player's is kept, in its place", r.text.compare(0, seven.size(), seven) == 0);
    const auto readsToday = [](const std::string& text) {
        const hs::Config now = hs::Parse(true, hs::Migrated(text));
        const hs::Config beta = hs::Parse(true, hs::kBetaTable);
        bool same = now.spells.size() == beta.spells.size() && hs::Collisions(now) == 0;
        for (size_t i = 0; same && i < now.spells.size(); ++i) same = now.spells[i].signs == beta.spells[i].signs;
        return same;
    };
    Check("hand_signs: it reads as today's spells, Kanashibari too, with the player's menutap",
          readsToday(r.text) && hs::Migrated(r.text).find("spell kanashibari L+90R-90 out in\n") != std::string::npos &&
              hs::Migrated(r.text).find("menutap 0.2\n") != std::string::npos);
    // The owner's file of 2026-12-17: the Legends copies' table with menutap 0.2.
    std::string legends = hs::kBetaLegends;
    legends.replace(legends.find("menutap 1"), 9, "menutap 0.2");
    r = mg::Decide(legends, Today("hand_signs.txt"), mg::PastTexts("hand_signs.txt"), signs);
    Check("hand_signs: the Legends copies' table, tuned: settle added alone",
          r.outcome == mg::Outcome::Merged && r.text == legends + "settle 0.1\n" && readsToday(r.text));
    r = mg::Decide(r.text, Today("hand_signs.txt"), mg::PastTexts("hand_signs.txt"), signs);
    Check("hand_signs: looked at again: nothing more to add", r.outcome == mg::Outcome::Tuned || r.outcome == mg::Outcome::Custom);
    // A sign the player moved: the table is theirs. What does not clash is added, the rest is not.
    std::string moved = hs::kBetaLegends;
    moved.replace(moved.find("spell kemuri R-90"), 17, "spell kemuri L-90R+90 out");
    moved.replace(moved.find("spell spirit_dog L-90R+90"), 25, "spell spirit_dog R-90 R+90");
    r = mg::Decide(moved, Today("hand_signs.txt"), mg::PastTexts("hand_signs.txt"), signs);
    const hs::Config theirs = hs::Parse(true, hs::Migrated(r.text));
    const auto added = [&](const char* line) { return std::find(r.added.begin(), r.added.end(), line) != r.added.end(); };
    Check("hand_signs: moved signs: every line of the player's kept, no chain in another's way",
          r.outcome == mg::Outcome::Merged && r.text.compare(0, moved.size(), moved) == 0 && hs::Collisions(theirs) == 0);
    Check("hand_signs: moved signs: the arts that fit are added (Gofu, Hitodama, Kagefumi)",
          added("spell gofu R-90 L+90") && added("spell hitodama R-90 L-90") && added("spell kagefumi L-90R+90 R+90"));
    Check("hand_signs: moved signs: not Onibi (Chi-Homura's sign starts it), not Tsukumo (the Spirit Dog is it)",
          !added("spell onibi L+90 R+90") && !added("spell tsukumo R-90 R+90") && !added("spell urami L-90R-90 L+90R+90"));
    // 2026-12-15: the four-sign Kanashibari as shipped: replaced by the three-sign table.
    r = mg::Decide(hs::kBetaNine, hs::kBetaTable, mg::PastTexts("hand_signs.txt"));
    Check("hand_signs: the four-sign kanashibari as shipped: replaced",
          r.outcome == mg::Outcome::Replaced && r.text == hs::kBetaTable);
    r = mg::Decide(std::string(hs::kBetaSeven) + "spell mine R+90 L+90\n", hs::kBetaTable, {hs::kBetaSeven});
    Check("hand_signs: a spell of the player's: custom", r.outcome == mg::Outcome::Custom);
    r = mg::Decide(hs::kShippedBefore, hs::kBetaTable, mg::PastTexts("hand_signs.txt"));
    Check("hand_signs: the first shipped table: replaced", r.outcome == mg::Outcome::Replaced);
    // Comments do not count as words (zones.txt). The 2026-12-14 text tuned: the open world's words
    // (2026-12-18, docs/WORLD-SPAWNS.md) are added; today's text tuned: tuned.
    r = mg::Decide("auto on\nlive 5\nnear 60\nfar 150\ndead_proxies on\n", Today("zones.txt"), mg::PastTexts("zones.txt"));
    Check("zones: the first text, a value changed, the comment gone: the open world's words added",
          r.outcome == mg::Outcome::Merged && r.added.size() == 7 && r.text.find("live 5\n") != std::string::npos &&
              r.text.find("view 100\n") != std::string::npos && r.text.find("mongols 3\n") != std::string::npos);
    r = mg::Decide("auto on\nlive 5\nnear 60\nfar 150\ndead_proxies on\nview 120\nview_los on\nview_near 10\nroads 75\n"
                   "road_steer on\nanimals 3\nmongols 3\n",
                   Today("zones.txt"), mg::PastTexts("zones.txt"));
    Check("zones: today's text, values changed, the comments gone: tuned", r.outcome == mg::Outcome::Tuned);
    r = mg::Decide("zone mine 1 2 3\nauto on\nlive 3\n", Today("zones.txt"), mg::PastTexts("zones.txt"));
    Check("zones: with a marked zone: the player's own", r.outcome == mg::Outcome::Custom);
}

void TestHistory() {
    bool all = true;
    for (const sh::Default& d : sh::All()) {
        bool found = false;
        for (const std::string& p : mg::PastTexts(sh::Narrow(d.file))) found = found || mg::Lines(p) == mg::Lines(d.text);
        if (!found) {
            all = false;
            std::printf("  not in ShippedHistory.h: %s (run python tools/shipped_history.py)\n", sh::Narrow(d.file).c_str());
        }
    }
    Check("history: today's shipped texts are all in ShippedHistory.h", all);
    bool oni = false;
    for (const std::string& p : mg::PastTexts("oni.txt")) oni = oni || p == kOniOld;
    Check("history: oni.txt's 2026-12-10 text is there", oni);
    Check("hash: line endings do not count", mg::Hash("a 1\r\nb\r\n") == mg::Hash("a 1\nb"));
}

std::string Read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

void Write(const fs::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
}

void TestApply() {
    const fs::path dir = fs::temp_directory_path() / "tsv_switch_migrate_selftest";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    const std::wstring d = dir.wstring() + L"\\";
    Write(dir / "oni.txt", kOniOld);                                                 // exact old
    Write(dir / "raids.txt", "on\n");                                                // exact old
    Write(dir / "main_menu.txt", "vr off\n");                                        // tuned
    Write(dir / "fortress.txt", "my own words\n");                                   // custom
    Write(dir / "items.txt.off", "grants block\n");                                  // set aside
    Write(dir / "save.txt", "");                                                     // never
    Write(dir / "jump.txt", Today("jump.txt"));                                      // current
    Write(dir / "oni.txt.bak-20261215", "an older backup\n");                       // taken name
    const auto reports = mg::Apply(d, "20261215");
    auto find = [&](const char* name) -> const mg::Report* {
        for (const auto& r : reports) {
            if (r.name == name) return &r;
        }
        return nullptr;
    };
    const mg::Report* oni = find("oni.txt");
    Check("apply: oni.txt replaced", oni && oni->outcome == mg::Outcome::Replaced && !oni->failed &&
                                         Read(dir / "oni.txt") == kOniNow);
    Check("apply: oni.txt backed up beside the taken name",
          oni && oni->backup == "oni.txt.bak-20261215-2" && Read(dir / "oni.txt.bak-20261215-2") == kOniOld &&
              Read(dir / "oni.txt.bak-20261215") == "an older backup\n");
    Check("apply: raids.txt replaced", Read(dir / "raids.txt") == Today("raids.txt"));
    const mg::Report* menu = find("main_menu.txt");
    Check("apply: main_menu.txt merged", menu && menu->outcome == mg::Outcome::Merged &&
                                             Read(dir / "main_menu.txt") == "vr off\nyard on\n" &&
                                             Read(dir / ("main_menu.txt.bak-20261215")) == "vr off\n");
    const mg::Report* fort = find("fortress.txt");
    Check("apply: fortress.txt custom, untouched", fort && fort->outcome == mg::Outcome::Custom &&
                                                       Read(dir / "fortress.txt") == "my own words\n" &&
                                                       !fs::exists(dir / "fortress.txt.bak-20261215"));
    Check("apply: items.txt.off kept, no items.txt made",
          !find("items.txt") && !fs::exists(dir / "items.txt") && Read(dir / "items.txt.off") == "grants block\n");
    Check("apply: save.txt never looked at", !find("save.txt") && Read(dir / "save.txt").empty());
    const mg::Report* jump = find("jump.txt");
    Check("apply: jump.txt current, no backup", jump && jump->outcome == mg::Outcome::Current && jump->backup.empty());
    Check("apply: log lines", oni && mg::LogLine(*oni).find("oni.txt: an older shipped default, replaced") != std::string::npos &&
                                  menu && mg::LogLine(*menu).find("yard on") != std::string::npos &&
                                  jump && mg::LogLine(*jump).empty());
    // The ledger: a second start looks at nothing; a player's change back is kept.
    Write(dir / "oni.txt", kOniOld);
    const auto again = mg::Apply(d, "20261216");
    Check("apply: second start looks at nothing (ledger)", again.empty() && Read(dir / "oni.txt") == kOniOld);
    const auto ledger = mg::ParseLedger(Read(dir / "tsushimavr_migrated.txt"));
    Check("apply: ledger has oni.txt by today's hash", ledger.count("oni.txt") && ledger.at("oni.txt") == mg::HashText(kOniNow));
    Check("apply: ledger has no file that was not there", !ledger.count("items.txt") && !ledger.count("save.txt"));
    fs::remove_all(dir, ec);
}

}  // namespace

int main() {
    TestDecide();
    TestHistory();
    TestApply();
    std::printf("switch_migrate_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
