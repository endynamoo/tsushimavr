// Offline checks for the effect catalogue (src/game/EffectCatalogue.h): the game's string hash,
// the entries and their words, the names' hashes as found in the game's data, the prefab table's
// search, and the first name a table holds.
//
//   build\bin\effect_catalogue_selftest.exe

#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <utility>
#include <string>

#include "game/EffectCatalogue.h"

using namespace tsv::fxcat;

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

void TestHash() {
    // Hashes read in the exe (joint lookups at +0x5B4705, +0xB712C2..+0xB7131C).
    Check("hash: c_hips", NameHash("c_hips") == 0xF4965128FAull);
    Check("hash: c_head", NameHash("c_head") == 0xF49650839Cull);
    Check("hash: c_prop_1 and c_prop_2", NameHash("c_prop_1") == 0x26124D93678D8Full &&
                                             NameHash("c_prop_2") == 0x26124D93678D90ull);
    Check("hash: r_palm_ik", NameHash("r_palm_ik") == 0x1146484F0BA43C0Eull);
    // Hashes found in the game's data (core_common.sprig's scripts, 2026-12-08).
    Check("hash: fx_legends_vampsword_loop", NameHash("fx_legends_vampsword_loop") == 0xD455F559C25A223Aull);
    Check("hash: fx_legends_vampsword_leech_loop",
          NameHash("fx_legends_vampsword_leech_loop") == 0x739603E88C97108Eull);
    Check("hash: fx_torch_ignite", NameHash("fx_torch_ignite") == 0xFBF5975563C195E8ull);
    Check("hash: fireblade", NameHash("fireblade") == 0x0F7C731603715C16ull);
    Check("hash: lower case, as the game", NameHash("FX_Torch_Ignite") == NameHash("fx_torch_ignite"));
    Check("hash: empty and null are 0", NameHash("") == 0 && NameHash(static_cast<const char*>(nullptr)) == 0);
    Check("hash: std::string the same", NameHash(std::string("c_hips")) == 0xF4965128FAull);
    static_assert(NameHash("c_hips") == 0xF4965128FAull, "the hash is constexpr");
}

void TestEntries() {
    Check("entries: some", kCount >= 10);
    std::set<std::string> words;
    bool named = true, unique = true, hashes = true, placed = true;
    for (const Entry& e : kCatalogue) {
        unique = unique && words.insert(e.word).second;
        if (e.alias) unique = unique && words.insert(e.alias).second;
        named = named && e.names[0] != nullptr && e.what && e.what[0];
        for (int i = 0; i < kMostNames && e.names[i]; ++i) hashes = hashes && NameHash(e.names[i]) != 0;
        placed = placed && std::strcmp(PlaceName(e.place), "?") != 0;
        // A word is a single lower-case word chi_homura.txt can carry.
        for (const char* c = e.word; *c; ++c) named = named && *c >= 'a' && *c <= 'z';
    }
    Check("entries: words and aliases unique", unique);
    Check("entries: each has a name, a description and a plain word", named);
    Check("entries: every name hashes", hashes);
    Check("entries: every place named", placed);
    Check("entries: the defaults", std::strcmp(At(0)->word, "fireblade") == 0 &&
                                       std::strcmp(At(7)->word, "burn") == 0 &&
                                       At(0)->place == Place::Blade && At(7)->place == Place::Aura);
    Check("entries: the words the owner named", Find("fireblade") && Find("ashes") && Find("glow"));
}

void TestFind() {
    Check("find: by word", Find("vampsword") && std::strcmp(Find("vampsword")->names[0],
                                                            "fx_legends_vampsword_loop") == 0);
    Check("find: by alias", Find("embers") == Find("ashes") && Find("flame") == Find("fireblade"));
    Check("find: any case", Find("FireBlade") == Find("fireblade"));
    Check("find: not a prefix", Find("fire") == nullptr && Find("firebladex") == nullptr);
    Check("find: nothing", Find("") == nullptr && Find("points") == nullptr && Find("off") == nullptr);
    Check("find: index and back", At(IndexOf(Find("leech"))) == Find("leech") && IndexOf(nullptr) == -1 &&
                                      At(-1) == nullptr && At(kCount) == nullptr);
    uint64_t h[kMostNames] = {};
    const int n = Hashes(*Find("fireblade"), h, kMostNames);
    Check("find: the fire blade's names in order", n >= 2 && h[0] == NameHash("fire_blade") &&
                                                         h[n - 1] == NameHash("fx_fire_arrow_loop"));
    Check("find: hashes kept to the room given", Hashes(*Find("fireblade"), h, 1) == 1);
    Check("name of: a catalogue hash", NameOf(0xD455F559C25A223Aull) &&
                                           std::strcmp(NameOf(0xD455F559C25A223Aull),
                                                       "fx_legends_vampsword_loop") == 0);
    Check("name of: an unknown hash", NameOf(0x1234) == nullptr);
    Check("psys kind", IsPsys(0x3C8) && !IsPsys(0x3C9) && !IsPsys(0));
}

void TestRows() {
    // A table sorted signed, as the game's search wants (a hash above 2^63 sorts first).
    const uint64_t rows[] = {0xF000000000000001ull, 0xA1, 0x10, 0xA2, 0x20, 0xA3,
                             NameHash("fire_blade"), 0xA4, 0x7FFFFFFFFFFFFFFFull, 0xA5};
    Check("rows: found", FindRow(rows, 5, 0x20) == 2);
    Check("rows: a hash above 2^63 (signed order)", FindRow(rows, 5, 0xF000000000000001ull) == 0);
    Check("rows: the last", FindRow(rows, 5, 0x7FFFFFFFFFFFFFFFull) == 4);
    Check("rows: missing", FindRow(rows, 5, 0x11) == -1 && FindRow(rows, 0, 0x10) == -1);
    uint64_t want[] = {NameHash("fireblade"), NameHash("fire_blade"), NameHash("flame_sword")};
    const int at = FirstThere(want, 3, [&](uint64_t h) { return FindRow(rows, 5, h) >= 0; });
    Check("rows: the first name a table holds, in the entry's order", at == 1);
    // core_common's table rows (file +0x1CBDA858, +0x1CBDA6C8): the names found there.
    Check("hash: fire_blade, a table row", NameHash("fire_blade") == 0x1C1967A7C7053839ull);
    Check("hash: arrow_fire, a table row", NameHash("arrow_fire") == 0xD18FED74256417E8ull);
    Check("rows: none there", FirstThere(want, 1, [&](uint64_t h) { return FindRow(rows, 5, h) >= 0; }) == -1);
}


void TestHolder() {
    // A row's second word is a holder; the resource is its first word (+0x9D4DED).
    std::map<uint64_t, uint64_t> memory = {{0x200000, 0x7000000}, {0x200008, 0}};
    auto read = [&](uint64_t a, uint64_t* out) {
        const auto it = memory.find(a);
        if (it == memory.end()) return false;
        *out = it->second;
        return true;
    };
    Check("holder: the resource is the holder's first word", RowResource(0x200000, read) == 0x7000000);
    Check("holder: an empty holder is none", RowResource(0x200008, read) == 0);
    Check("holder: an unreadable holder is none", RowResource(0x300000, read) == 0);
    Check("holder: a null holder is none (not read)", RowResource(0, read) == 0);
}

void TestOrder() {
    const Owner katana[] = {{0xA0, 0x1A, Source::Katana}, {0xA1, 0x1B, Source::KatanaParent}};
    // Jin's chain: his own, then a parent whose table is the katana's parent's (read once).
    const Owner jin[] = {{0xB0, 0x2A, Source::Jin}, {0xB1, 0x1B, Source::JinParent},
                         {0xB2, 0x2C, Source::JinParent}};
    const Owner things[] = {{0xC0, 0x3A, Source::JinThing}, {0xC1, 0x2A, Source::JinThing},
                            {0xC2, 0, Source::JinThing}};
    Owner out[16];
    int n = SearchOrder(true, katana, 2, jin, 3, things, 3, out, 16);
    Check("order: the blade looks in the katana's chain first, then Jin's, then his things",
          n == 5 && out[0].table == 0x1A && out[0].source == Source::Katana && out[1].table == 0x1B &&
              out[1].source == Source::KatanaParent && out[2].table == 0x2A &&
              out[2].source == Source::Jin && out[3].table == 0x2C && out[4].table == 0x3A &&
              out[4].source == Source::JinThing);
    n = SearchOrder(false, katana, 2, jin, 3, things, 3, out, 16);
    Check("order: the aura looks in Jin's chain first",
          n == 5 && out[0].table == 0x2A && out[1].table == 0x1B && out[1].source == Source::JinParent &&
              out[2].table == 0x2C && out[3].table == 0x1A && out[4].table == 0x3A);
    Check("order: a table seen once is not added again, nor a 0 table",
          AddOwner(out, 5, 16, 0xD0, 0x2A, Source::JinThing) == 5 &&
              AddOwner(out, 5, 16, 0xD0, 0, Source::JinThing) == 5);
    Check("order: kept to the room", SearchOrder(true, katana, 2, jin, 3, things, 3, out, 3) == 3);
    Check("order: no katana is Jin's chain alone",
          SearchOrder(true, nullptr, 0, jin, 3, nullptr, 0, out, 16) == 3 && out[0].source == Source::Jin);
    // The first table that holds the name wins.
    n = SearchOrder(true, katana, 2, jin, 3, things, 3, out, 16);
    const std::set<std::pair<uint64_t, uint64_t>> holds = {{0x2C, 7}, {0x3A, 7}, {0x3A, 8}};
    auto has = [&](uint64_t table, uint64_t h) { return holds.count({table, h}) != 0; };
    Check("order: found in the first table holding it (a parent of Jin's, not his thing's)",
          FirstOwner(out, n, 7, has) == 3 && out[FirstOwner(out, n, 7, has)].source == Source::JinParent);
    Check("order: found in a thing's table only", FirstOwner(out, n, 8, has) == 4);
    Check("order: not found", FirstOwner(out, n, 9, has) == -1);
    bool named = true;
    for (Source s : {Source::Katana, Source::KatanaParent, Source::Jin, Source::JinParent,
                     Source::JinThing, Source::Live}) {
        named = named && std::strcmp(SourceName(s), "?") != 0;
    }
    Check("order: every source named for the log", named);
}

}  // namespace

int main() {
    TestHash();
    TestEntries();
    TestFind();
    TestRows();
    TestHolder();
    TestOrder();
    std::printf("effect_catalogue_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
