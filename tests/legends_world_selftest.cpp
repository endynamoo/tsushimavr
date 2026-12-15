// Offline checks for legends_world.txt (src/game/LegendsWorld.h): its words, the look's
// parameter list, how an entry of the blended set is written to the log, and the red: its
// preset, overrides, the camp weight and the easing.
//
//   build\bin\legends_world_selftest.exe

#include <cstdint>
#include <cstdio>
#include <cmath>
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
        s = Parse(true, "probe blue 2", &bad);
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

    // --- The red ---------------------------------------------------------------------------
    auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
    // The preset: every parameter one of the look's, no repeats, the start values asked for.
    {
        bool known = true, unique = true;
        for (int i = 0; i < kRedPresetCount; ++i) {
            if (!*NameOf(kRedPreset[i].id)) known = false;
            for (int k = 0; k < i; ++k)
                if (kRedPreset[k].id == kRedPreset[i].id) unique = false;
        }
        Check("preset params in the look", known);
        Check("preset params unique", unique);
        auto find = [](int id) -> const Red* {
            for (int i = 0; i < kRedPresetCount; ++i)
                if (kRedPreset[i].id == id) return &kRedPreset[i];
            return nullptr;
        };
        // 2026-12-15: the red is the sun's light, not an overlay; softer than the first look.
        const Red* d = find(37);
        Check("preset desaturation mild", d && d->op == Op::AtLeast && d->v[0] > 0.0f && d->v[0] <= 0.2f);
        Check("preset has no overlay wash", !find(44) && !find(45));
        Check("preset keeps the contrast", !find(41) && !find(42));
        const Red* wb = find(283);
        Check("preset white balance warm, mild", wb && wb->type == kRgb && wb->v[0] > wb->v[1] &&
                                                     wb->v[1] > wb->v[2] && wb->v[2] >= 0.6f);
        const Red* sun = find(200);
        Check("preset sun red, its luminance kept near", sun && sun->op == Op::Times && sun->v[0] > 1.0f &&
                                                             sun->v[0] > sun->v[1] &&
                                                             0.2126f * sun->v[0] + 0.7152f * sun->v[1] +
                                                                     0.0722f * sun->v[2] > 0.65f);
        Check("preset fog, sun, clouds", find(9) && find(21) && find(200) && find(244));
    }
    // The saturation.
    {
        float c[3] = {1.0f, 0.5f, 0.3f};
        const float luma = 0.2126f * 1.0f + 0.7152f * 0.5f + 0.0722f * 0.3f;
        SaturatedColour(c, 1.0f);
        Check("saturation 1 as given", near(c[0], 1.0f) && near(c[1], 0.5f) && near(c[2], 0.3f));
        SaturatedColour(c, 0.0f);
        Check("saturation 0 grey", near(c[0], luma) && near(c[1], luma) && near(c[2], luma));
        float h[3] = {1.0f, 0.5f, 0.3f};
        SaturatedColour(h, 0.5f);
        Check("saturation keeps the luminance", near(0.2126f * h[0] + 0.7152f * h[1] + 0.0722f * h[2], luma) &&
                                                    near(h[0], (1.0f + luma) * 0.5f));
        float bad[3] = {1.0f, 0.5f, 0.3f};
        SaturatedColour(bad, 7.0f);
        Check("saturation clamped", near(bad[0], 1.0f));
        Check("saturation default 0.75", near(Parse(true, "red").saturation, 0.75f));
        Check("saturation word", near(Parse(true, "red saturation 0.4").saturation, 0.4f) &&
                                     near(Parse(true, "red saturation 3").saturation, 1.0f));
        Check("saturation not same", !Same(Parse(true, "red"), Parse(true, "red saturation 0.5")));
        // The recipe's colours are the preset's at that saturation; floats and overrides untouched.
        const std::vector<Red> full = Recipe(Parse(true, "red saturation 1"));
        const std::vector<Red> soft = Recipe(Parse(true, "red"));
        bool same = full.size() == static_cast<size_t>(kRedPresetCount) && soft.size() == full.size();
        for (size_t i = 0; same && i < full.size(); ++i) {
            const Red& p = kRedPreset[i];
            same = near(full[i].v[0], p.v[0]) && near(full[i].v[1], p.v[1]) && near(full[i].v[2], p.v[2]);
            if (p.type == kRgb) {
                float e[3] = {p.v[0], p.v[1], p.v[2]};
                SaturatedColour(e, 0.75f);
                same = same && near(soft[i].v[0], e[0]) && near(soft[i].v[2], e[2]) &&
                       soft[i].v[0] - soft[i].v[2] < p.v[0] - p.v[2];
            } else {
                same = same && near(soft[i].v[0], p.v[0]);
            }
        }
        Check("recipe colours at the saturation", same);
        const std::vector<Red> o = Recipe(Parse(true, "red saturation 0 set sun_color 1 0.2 0.1"));
        bool overrideKept = false;
        for (const Red& x : o)
            if (x.id == 200) overrideKept = near(x.v[1], 0.2f);
        Check("override not desaturated", overrideKept);
    }
    // The words.
    {
        Settings s = Parse(true, "probe");
        Check("red off by default", s.on && !s.red);
        s = Parse(true, "red");
        Check("red", s.red && near(s.strength, 0.7f) && s.nearM == 80.0f && s.farM == 250.0f &&
                         s.easeMs == 2000 && !s.everywhere);
        s = Parse(true, "red on");
        Check("red on", s.red);
        s = Parse(true, "red off probe");
        Check("red off", !s.red && s.probe);
        s = Parse(true, "red 0.5");
        Check("red 0.5", s.red && near(s.strength, 0.5f));
        s = Parse(true, "RED\nnear 40 far 120 strength 0.7 ease 3 everywhere");
        Check("near far strength ease everywhere", s.red && s.nearM == 40.0f && s.farM == 120.0f &&
                                                       near(s.strength, 0.7f) && s.easeMs == 3000 &&
                                                       s.everywhere);
        s = Parse(true, "red strength 4 near 1 ease 99");
        Check("clamped", s.strength == 1.0f && s.nearM == 5.0f && s.easeMs == 30000);
        s = Parse(true, "red near 300");
        Check("far follows a near past it", s.farM > s.nearM);
        s = Parse(true, "red near 100 far 50");
        Check("far given under near", s.nearM == 100.0f && s.farM == 101.0f);
        s = Parse(true, "off\nred");
        Check("off: no red", !s.on && !s.red);
        Check("red not same", !Same(Parse(true, "red"), Parse(true, "red near 81")));
    }
    // Overrides.
    {
        int bad = 0;
        Settings s = Parse(true, "red set desaturation 0.6 set WHITE_BALANCE 1 0.3 0.2 set "
                                 "vignette_width 0.8 set cloud_density off set nothing 1",
                           &bad);
        Check("overrides parsed", s.overrides.size() == 4);
        Check("unknown param counted", bad == 3);  // "set", "nothing" and "1"
        Check("override float", s.overrides[0].id == 37 && s.overrides[0].n == 1 &&
                                    near(s.overrides[0].v[0], 0.6f));
        Check("override rgb", s.overrides[1].id == 283 && s.overrides[1].n == 3 &&
                                  near(s.overrides[1].v[2], 0.2f));
        Check("override off", s.overrides[3].id == 244 && s.overrides[3].off);
        s = Parse(true, "red set volfog_scattering -2");
        Check("negative value", s.overrides.size() == 1 && near(s.overrides[0].v[0], -2.0f));
        s = Parse(true, "red set desaturation 0.5 set desaturation 0.7");
        Check("later set replaces", s.overrides.size() == 1 && near(s.overrides[0].v[0], 0.7f));
        Check("overrides not same", !Same(Parse(true, "red set desaturation 0.5"),
                                          Parse(true, "red set desaturation 0.6")));
        s = Parse(true, "red set desaturation");
        Check("set without a value ignored", s.overrides.empty());

        s = Parse(true, "red set desaturation 0.6 set WHITE_BALANCE 0.9 set vignette_width 0.8 set "
                        "cloud_density off set sun_color 1 0.2 0.1");
        const std::vector<Red> r = Recipe(s);
        auto in = [&](int id) -> const Red* {
            for (const Red& x : r)
                if (x.id == id) return &x;
            return nullptr;
        };
        Check("recipe size", r.size() == static_cast<size_t>(kRedPresetCount) - 1 + 1);
        Check("recipe float override To", in(37) && in(37)->op == Op::To && near(in(37)->v[0], 0.6f));
        Check("recipe rgb one value to all three", in(283) && in(283)->type == kRgb &&
                                                       near(in(283)->v[1], 0.9f) && near(in(283)->v[2], 0.9f));
        Check("recipe new param either type", in(40) && in(40)->type == -1);
        Check("recipe off removes", !in(244));
        Check("recipe rgb override", in(200) && in(200)->op == Op::To && near(in(200)->v[1], 0.2f));
        Check("recipe plain is the preset", Recipe(Parse(true, "red")).size() ==
                                                static_cast<size_t>(kRedPresetCount));
    }
    // Writing into a set.
    {
        static uint8_t set[kEntry * kSetCount];
        auto fill = [&]() {
            const float zero = 0.0f;
            for (int id = 0; id < kSetCount; ++id) Entry(set + id * kEntry, id, 0, &zero, 4);
            const float wb[4] = {0.787f, 0.903f, 1.0f, 1.0f};
            Entry(set + 283 * kEntry, 283, 4, wb, 16);
            const float sun[4] = {1.0f, 0.949f, 0.934f, 0.934f};
            Entry(set + 200 * kEntry, 200, 4, sun, 16);
            const float fog = 6.0f;
            Entry(set + 9 * kEntry, 9, 0, &fog, 4);
            const float desat = 0.5f;
            Entry(set + 37 * kEntry, 37, 0, &desat, 4);
        };
        auto f = [&](int id, int c) {
            float v[4];
            std::memcpy(v, set + id * kEntry, 16);
            return v[c];
        };
        fill();
        static uint8_t before[sizeof(set)];
        std::memcpy(before, set, sizeof(set));
        const std::vector<Red> r = Recipe(Parse(true, "red saturation 1"));
        Check("weight 0 writes nothing", ApplyRed(set, r, 0.0f) == 0 &&
                                             std::memcmp(before, set, sizeof(set)) == 0);
        const int wrote = ApplyRed(set, r, 1.0f);
        // VOLFOG_ALBEDO and VOLFOG_RAYLEIGH_COLOR are floats in this fake set: left alone.
        Check("type mismatch left alone", wrote == kRedPresetCount - 2 && f(14, 0) == 0.0f && f(21, 0) == 0.0f);
        Check("white balance to", near(f(283, 0), 1.0f) && near(f(283, 1), 0.80f) && near(f(283, 2), 0.66f));
        Check("4th follows blue", near(f(283, 3), 0.66f));
        Check("sun times", near(f(200, 0), 1.10f) && near(f(200, 1), 0.949f * 0.62f) &&
                               near(f(200, 2), 0.934f * 0.42f) && near(f(200, 3), f(200, 2)));
        Check("fog add", near(f(9, 0), 7.5f));
        Check("desaturation at least keeps a higher game's", near(f(37, 0), 0.5f));
        Check("no overlay written", f(44, 0) == 0.0f && f(45, 0) == 0.0f);
        Check("cloud density at least", near(f(244, 0), 0.20f));
        fill();
        ApplyRed(set, r, 0.5f);
        Check("half weight", near(f(9, 0), 6.75f) && near(f(283, 1), 0.903f + (0.80f - 0.903f) * 0.5f));
        fill();
        const float nan = std::nanf("");
        Entry(set + 9 * kEntry, 9, 0, &nan, 4);
        const Red fogAdd{9, Op::Add, kFloat, {2.0f}};
        Check("insane value left alone", !ApplyOne(set, fogAdd, 1.0f));
        fill();
        Entry(set + 9 * kEntry, 10, 0, &nan, 4);
        Check("moved entry left alone", !ApplyOne(set, fogAdd, 1.0f));
        fill();
        const Red either{37, Op::To, -1, {0.9f, 0.9f, 0.9f}};
        Check("either type: float", ApplyOne(set, either, 1.0f) && near(f(37, 0), 0.9f));
        const Red eitherRgb{283, Op::To, -1, {0.2f, 0.2f, 0.2f}};
        Check("either type: rgb", ApplyOne(set, eitherRgb, 1.0f) && near(f(283, 1), 0.2f));
    }
    // The camp weight.
    {
        Check("no camp: 0", CampWeight(-1.0f, 80.0f, 250.0f) == 0.0f);
        Check("at the camp: 1", CampWeight(0.0f, 80.0f, 250.0f) == 1.0f);
        Check("within near: 1", CampWeight(80.0f, 80.0f, 250.0f) == 1.0f);
        Check("at far: 0", CampWeight(250.0f, 80.0f, 250.0f) == 0.0f);
        Check("beyond far: 0", CampWeight(900.0f, 80.0f, 250.0f) == 0.0f);
        Check("halfway: 0.5", near(CampWeight(165.0f, 80.0f, 250.0f), 0.5f));
        const float a = CampWeight(100.0f, 80.0f, 250.0f), b = CampWeight(200.0f, 80.0f, 250.0f);
        Check("falls with distance", a > b && a < 1.0f && b > 0.0f);
        Check("far under near: a step", CampWeight(90.0f, 80.0f, 50.0f) == 0.0f &&
                                            CampWeight(70.0f, 80.0f, 50.0f) == 1.0f);
    }
    // The easing.
    {
        Ease e;
        uint64_t t = 1000;
        e.Step(1.0f, t, 2000, false);
        Check("first step: nothing", e.w == 0.0f);
        for (int i = 0; i < 62; ++i) e.Step(1.0f, t += 16, 2000, false);  // ~1 s
        Check("1 s in: about half", e.w > 0.45f && e.w < 0.55f);
        for (int i = 0; i < 70; ++i) e.Step(1.0f, t += 16, 2000, false);
        Check("2 s in: full", e.w == 1.0f);
        e.Step(1.0f, t += 5000, 2000, false);
        Check("a long gap is one frame", e.w == 1.0f);
        e.Step(0.0f, t += 5000, 2000, false);
        Check("a long gap down is one frame", e.w > 0.98f);
        for (int i = 0; i < 200; ++i) e.Step(0.0f, t += 16, 2000, false);
        Check("eases out to 0", e.w == 0.0f);
        for (int i = 0; i < 200; ++i) e.Step(0.4f, t += 16, 2000, false);
        Check("holds a partial target", near(e.w, 0.4f));
        e.Step(1.0f, t += 16, 2000, true);
        Check("a cut drops at once", e.w == 0.0f);
        e.Step(1.0f, t += 16, 0, false);
        Check("ease 0: at once", e.w == 1.0f);
    }

    // The red's trigger (2026-12-09): live Oni, Oni-held camps; everywhere and camps test words.
    {
        Settings s = Parse(true, "red");
        Check("trigger: defaults", !s.camps && s.campRadiusM == 120.0f && s.fallMs == 500 &&
                                       near(s.strength, 0.7f));
        s = Parse(true, "red camps camp 60 fall 0.2");
        Check("trigger: words", s.camps && s.campRadiusM == 60.0f && s.fallMs == 200);
        s = Parse(true, "red camp 1 fall 99");
        Check("trigger: clamped", s.campRadiusM == 10.0f && s.fallMs == 30000);
        Check("trigger: same", Same(Parse(true, "red"), Parse(true, "red")) &&
                                   !Same(Parse(true, "red"), Parse(true, "red camps")));

        RedPick p = RedFor(false, false, -1.0f, -1.0f, 30.0f, 80.0f, 250.0f);
        Check("trigger: a camp with no Oni: no red", p.target == 0.0f && p.why == RedWhy::None);
        p = RedFor(false, true, -1.0f, -1.0f, 30.0f, 80.0f, 250.0f);
        Check("trigger: camps (test word): the camp", p.target == 1.0f && p.why == RedWhy::Camp);
        p = RedFor(true, false, -1.0f, -1.0f, -1.0f, 80.0f, 250.0f);
        Check("trigger: everywhere", p.target == 1.0f && p.why == RedWhy::Everywhere);
        p = RedFor(false, false, 40.0f, -1.0f, -1.0f, 80.0f, 250.0f);
        Check("trigger: a live Oni near: full", p.target == 1.0f && p.why == RedWhy::Oni && p.distM == 40.0f);
        p = RedFor(false, false, 200.0f, -1.0f, -1.0f, 80.0f, 250.0f);
        Check("trigger: a far Oni behind: partial", p.target > 0.0f && p.target < 0.5f && p.why == RedWhy::Oni);
        p = RedFor(false, false, 200.0f, -1.0f, -1.0f, 80.0f, 250.0f, true);
        Check("trigger: a far Oni ahead: full", p.target == 1.0f && p.why == RedWhy::Oni);
        p = RedFor(false, false, 300.0f, -1.0f, -1.0f, 80.0f, 250.0f, true);
        Check("trigger: beyond far: none", p.target == 0.0f && p.why == RedWhy::None);
        p = RedFor(false, false, 240.0f, 50.0f, -1.0f, 80.0f, 250.0f);
        Check("trigger: an Oni-held camp near", p.target == 1.0f && p.why == RedWhy::OniCamp);
        p = RedFor(false, false, 50.0f, 50.0f, -1.0f, 80.0f, 250.0f);
        Check("trigger: a tie goes to the Oni", p.why == RedWhy::Oni);
        p = RedFor(false, false, -1.0f, -1.0f, -1.0f, 80.0f, 250.0f);
        Check("trigger: no Oni at all", p.target == 0.0f && p.why == RedWhy::None);

        const float camps[3][2] = {{0.0f, 0.0f}, {500.0f, 0.0f}, {100.0f, 0.0f}};
        const float oni[2][2] = {{510.0f, 20.0f}, {90.0f, 300.0f}};
        const float jin[2] = {0.0f, 0.0f};
        int which = -1, in = 0;
        float m = NearestOniCampM(camps, 3, oni, 2, jin, 120.0f, &which, &in);
        Check("oni camp: only the camp with an Oni in it", which == 1 && in == 1 && near(m, 500.0f));
        m = NearestOniCampM(camps, 3, oni, 0, jin, 120.0f, &which, &in);
        Check("oni camp: the Oni down, no Oni-held camp", m < 0.0f);
        m = NearestOniCampM(camps, 3, oni, 2, jin, 400.0f, &which, &in);
        Check("oni camp: a wider radius, the nearest", which == 0 && near(m, 0.0f));
        which = -1;
        Check("nearest", near(NearestM(oni, 2, jin, &which), std::sqrt(90.0f * 90.0f + 300.0f * 300.0f)) &&
                             which == 1 && NearestM(oni, 0, jin) < 0.0f);

        const float at[2] = {0.0f, 0.0f};
        const float front[2] = {100.0f, 10.0f}, side[2] = {0.0f, 100.0f}, back[2] = {-100.0f, 0.0f};
        Check("ahead: in front", Ahead(at, 0.0f, front, 250.0f));
        Check("ahead: to the side is not", !Ahead(at, 0.0f, side, 250.0f));
        Check("ahead: the head turned to it", Ahead(at, 1.5707963f, side, 250.0f));
        Check("ahead: behind is not", !Ahead(at, 0.0f, back, 250.0f));
        Check("ahead: beyond far is not", !Ahead(at, 0.0f, front, 50.0f));

        Check("fall: down fast when the Oni are down", EaseMsFor(0.0f, 0.7f, RedWhy::None, 2000, 500) == 500);
        Check("fall: up at the ease", EaseMsFor(1.0f, 0.0f, RedWhy::Oni, 2000, 500) == 2000);
        Check("fall: a farther Oni eases", EaseMsFor(0.3f, 1.0f, RedWhy::Oni, 2000, 500) == 2000);
        Ease e;
        uint64_t t = 1000;
        for (int i = 0; i < 200; ++i) e.Step(1.0f, t += 16, 2000, false);
        int frames = 0;
        while (e.w > 0.0f && frames < 1000) {
            e.Step(0.0f, t += 16, EaseMsFor(0.0f, e.w, RedWhy::None, 2000, 500), false);
            ++frames;
        }
        Check("fall: to 0 in about half a second", frames >= 30 && frames <= 33);
    }

    std::printf("legends_world_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
