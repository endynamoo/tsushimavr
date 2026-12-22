// Offline checks for the village capture's file (src/game/VillagesCapture.h, docs/VILLAGES.md): the lines
// written and read back, a second session added to a first with nothing lost, a drifted marker kept in
// place, the vendors near a place, names cleaned, the "here" spots. Every place here is made up.
//   build\bin\villages_capture_selftest.exe

#include <cstdio>
#include <string>

#include "game/VillagesCapture.h"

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

using namespace tsv::villagescapture;
using tsv::kilevel::Region;

Place At(uint64_t id, const char* name, float xM, float yM, bool fortress = false) {
    Place p;
    p.id = id;
    p.name = name;
    p.fortress = fortress;
    p.area = static_cast<int>(id % 14);
    p.at = {xM * 100.0f, yM * 100.0f, 500.0f};
    p.type = fortress ? "Castle" : "Town";
    return p;
}

Reading First() {
    Reading r;
    r.borderM[0] = -2470.0f;
    r.borderM[1] = 2150.0f;
    r.places = {At(0xA1, "Heron Ford", 100, -5600), At(0xA2, "", -300, 400), At(0xF1, "High Rock", 0, 5000, true)};
    r.vendors = {{15, "Swordsmith", {13000, -560000, 500}},    // 30 m from A1
                 {18, "GeneralStore", {20000, -560000, 500}},  // 100 m: still near
                 {16, "Tailor", {20100, -560000, 500}},        // 101 m: not
                 {17, "Bowyer", {10000, -560000, 500}},        // not a kind the editor wants
                 {16, "Tailor", {0, 500000, 500}}};            // at the fortress
    return r;
}

void TestMerge() {
    Capture c;
    const Added a = Merge(&c, First());
    Check("first: three places, three vendors", a.places == 3 && a.vendors == 3 && a.drifted == 0 && c.places.size() == 3);
    Check("first: the regions from the borders", c.places[0].region == Region::Izuhara && c.places[1].region == Region::Toyotama &&
                                                     c.places[2].region == Region::Kamiagata);
    Check("first: the distances", c.vendors[0].distM == 30 && c.vendors[1].distM == 100 && c.vendors[2].place == 0xF1);
    const Added same = Merge(&c, First());
    Check("again: nothing new", !same.Any() && c.vendors.size() == 3 && c.places.size() == 3);

    // The round trip: the same text, nothing kept as not understood.
    AddHere(&c, {10500, -560100, 510}, true, -90.04f);
    AddHere(&c, {-29000, 41000, 0}, false, 0);
    const std::string text = Write(c);
    const Capture back = Parse(text);
    Check("round trip: the same text", Write(back) == text);
    Check("round trip: all read", back.places.size() == 3 && back.vendors.size() == 3 && back.heres.size() == 2 && back.kept.empty());
    Check("round trip: a here", back.heres.size() == 2 && back.heres[0].n == 1 && back.heres[0].hasYaw && back.heres[0].yaw == 270.0f &&
                                    back.heres[0].nearest == 0xA1 && back.heres[0].distM == 5 && !back.heres[1].hasYaw &&
                                    back.heres[1].nearest == 0xA2);

    // A second session that knows less, and other things: the file's own are all still there.
    Capture file = Parse(text);
    Reading r2;
    r2.borderM[0] = -2470.0f;
    r2.borderM[1] = 300.0f;                                                                // tuned since: A2 is Kamiagata's now
    r2.places = {At(0xA2, "Ash Hollow", -300, 900), At(0xA3, "Lantern Rest", 700, -100)};  // A2's marker drifted 500 m
    r2.vendors = {{18, "GeneralStore", {70000, -10000, 0}}};
    const Added b = Merge(&file, r2);
    Check("second: one new place, one name, one vendor", b.places == 1 && b.names == 1 && b.vendors == 1 && b.drifted == 1);
    Check("second: nothing lost", file.places.size() == 4 && file.vendors.size() == 4 && file.heres.size() == 2);
    const Place* a2 = FindPlace(file, 0xA2);
    Check("second: the drifted marker keeps its first place", a2 && a2->at.y == 40000.0f && a2->name == "Ash Hollow");
    Check("second: the region follows the border", a2 && a2->region == Region::Kamiagata && file.borderM[1] == 300.0f);
    Check("second: a name is not emptied", !Merge(&file, First()).Any() && FindPlace(file, 0xA2)->name == "Ash Hollow");
    Check("second: here goes on from the highest", AddHere(&file, {0, 0, 0}, true, 45.0f) == 3);
    Check("second: an unknown id has no place", FindPlace(file, 0xBB) == nullptr);
}

void TestText() {
    Check("name: quotes, breaks and spaces out", CleanName(" a\"b\nc\t ") == "abc");
    Check("name: never cut inside a letter", CleanName(std::string(79, 'a') + "\xC5\x8C") == std::string(79, 'a'));
    // Lines from a newer mod, broken lines and someone's own note stay as they are.
    const std::string odd =
        "# my note\n"
        "village 0xA1 \"One\" area=1 region=izuhara x=1 y=2 z=3 type=Town\n"
        "village 0xA2 Two area=1 region=izuhara x=1 y=2 z=3\n"
        "road 0x5 width=3\n"
        "near 0xA1 kind=15 x=1 y=oops z=3\n"
        "borders 5 1\n";
    const Capture c = Parse(std::string("\xEF\xBB\xBF") + kHeader + odd);
    Check("kept: the lines not understood", c.places.size() == 1 && c.vendors.empty() && c.kept.size() == 5 && !c.hasBorders);
    const Capture again = Parse(Write(c));
    Check("kept: over a write and a read", again.kept == c.kept && again.places.size() == 1);
    Check("crlf", Parse("here 4 x=1 y=2 z=3 yaw=90\r\nborders -1 1\r\n").heres.size() == 1);
    Check("empty", Write(Parse("")) == kHeader);
    Capture full;
    for (size_t i = 0; i < kMostHeres; ++i) AddHere(&full, {1, 2, 3}, false, 0);
    Check("here: the most, then no more", AddHere(&full, {1, 2, 3}, false, 0) == 0 && full.heres.size() == kMostHeres);
    Capture none;
    Check("here: no village known", AddHere(&none, {1, 2, 3}, true, 359.99f) == 1 && none.heres[0].nearest == 0 && none.heres[0].yaw == 0.0f);
}

}  // namespace

int main() {
    TestMerge();
    TestText();
    std::printf("villages_capture_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
