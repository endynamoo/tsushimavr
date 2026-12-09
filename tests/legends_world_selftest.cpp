// Offline checks for legends_world.txt (src/game/LegendsWorld.h): its words, the look's
// parameter list and how an entry of the blended set is written to the log.
//
//   build\bin\legends_world_selftest.exe

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/LegendsWorld.h"
#include "game/SteadyRender.h"

using namespace tsv::legendsworld;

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

void Entry(uint8_t* e, int id, int32_t type, const void* value, size_t size) {
    std::memset(e, 0, kEntry);
    std::memcpy(e, value, size);
    const int32_t i = id;
    std::memcpy(e + kIdAt, &i, 4);
    std::memcpy(e + kTypeAt, &type, 4);
}

}  // namespace

int main() {
    // The list: in the set, ascending, no repeats; the layout agrees with SteadyRender.h.
    bool ordered = true, inRange = true, named = true;
    for (int i = 0; i < kLookCount; ++i) {
        if (kLook[i].id < 0 || kLook[i].id >= kSetCount) inRange = false;
        if (i && kLook[i].id <= kLook[i - 1].id) ordered = false;
        if (!kLook[i].name || !*kLook[i].name) named = false;
    }
    Check("look ids in the set", inRange);
    Check("look ids ascending, no repeats", ordered);
    Check("look params named", named);
    Check("set count as steady", kSetCount == tsv::steady::kCount);
    Check("entry size as steady", kEntry == tsv::steady::kEntry);
    Check("id offset as steady", kIdAt == tsv::steady::kIdAt);
    Check("type offset as steady", kTypeAt == tsv::steady::kTypeAt);
    // The names the exe's table has at these numbers (dumped from build v1053.9.1110.1020).
    auto nameOf = [](int id) -> const char* {
        for (int i = 0; i < kLookCount; ++i)
            if (kLook[i].id == id) return kLook[i].name;
        return "";
    };
    Check("44 OVERLAY_COLOR", std::strcmp(nameOf(44), "OVERLAY_COLOR") == 0);
    Check("45 OVERLAY_OPACITY", std::strcmp(nameOf(45), "OVERLAY_OPACITY") == 0);
    Check("283 WHITE_BALANCE", std::strcmp(nameOf(283), "WHITE_BALANCE") == 0);
    Check("37 DESATURATION", std::strcmp(nameOf(37), "DESATURATION") == 0);
    Check("244 CLOUD_DENSITY", std::strcmp(nameOf(244), "CLOUD_DENSITY") == 0);
    Check("9 VOLFOG_SCATTERING", std::strcmp(nameOf(9), "VOLFOG_SCATTERING") == 0);

    // The file's words.
    {
        Settings s = Parse(false, "probe");
        Check("no file: off", !s.on && !s.probe);
        s = Parse(true, "");
        Check("empty file: on, no probe", s.on && !s.probe && s.probeMs == kProbeDefaultMs);
        s = Parse(true, "probe");
        Check("probe", s.on && s.probe && s.probeMs == kProbeDefaultMs);
        s = Parse(true, "PROBE 5  # every five seconds");
        Check("probe 5", s.probe && s.probeMs == 5000);
        s = Parse(true, "probe 0.1");
        Check("probe clamped low", s.probe && s.probeMs == kProbeLeastMs);
        s = Parse(true, "probe 999");
        Check("probe clamped high", s.probe && s.probeMs == kProbeMostMs);
        s = Parse(true, "probe\noff");
        Check("off wins", !s.on && !s.probe);
        s = Parse(true, "# probe");
        Check("comment", s.on && !s.probe);
        int bad = 0;
        s = Parse(true, "probe red 2", &bad);
        Check("unknown words counted", s.probe && s.probeMs == kProbeDefaultMs && bad == 2);
        Check("same", Same(Parse(true, "probe 3"), Parse(true, "probe")));
        Check("not same", !Same(Parse(true, "probe 4"), Parse(true, "probe")));
    }

    // Entries as text.
    {
        uint8_t e[kEntry];
        const float f = 0.25f;
        Entry(e, 37, 0, &f, 4);
        Check("float", FormatEntry(e) == "0.250 float");
        const float c[4] = {1.0f, 0.2f, 0.1f, 0.0f};
        Entry(e, 283, 4, c, 16);
        Check("rgb", FormatEntry(e) == "(1.000 0.200 0.100 0.000) rgb");
        Entry(e, 21, 1, c, 16);
        Check("vector", FormatEntry(e) == "(1.000 0.200 0.100 0.000) vector");
        const uint8_t one = 1;
        Entry(e, 56, 3, &one, 1);
        Check("bool", FormatEntry(e) == "1 bool");
        const int32_t n = -3;
        Entry(e, 5, 5, &n, 4);
        Check("int", FormatEntry(e) == "-3 int");
        const uint64_t q = 0xABCDEFull;
        Entry(e, 7, 2, &q, 8);
        Check("oid", FormatEntry(e) == "0xABCDEF oid");
        Entry(e, 7, 9, &q, 8);
        Check("unknown type", FormatEntry(e) == "? type 9");

        uint8_t set[kEntry * kSetCount] = {};
        for (int id = 0; id < kSetCount; ++id) Entry(set + id * kEntry, id, 0, &f, 4);
        Check("entry at its place", EntryAt(set, 44) && EntryAt(set, 0) && EntryAt(set, 352));
        Check("entry out of range", !EntryAt(set, -1) && !EntryAt(set, kSetCount));
        Entry(set + 44 * kEntry, 45, 0, &f, 4);
        Check("entry moved", !EntryAt(set, 44));
    }

    std::printf("legends_world_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
