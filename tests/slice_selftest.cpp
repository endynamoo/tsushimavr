// Offline checks for mesh slicing's pure part (src/render/Slice.h): slice.txt, shader
// containers (DXIL and DXBC, their output signatures), root signatures, matrices in memory,
// passes and the stage-0 verdict.
//
//   build\bin\slice_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "render/Slice.h"
#include "render/SliceCut.h"

using namespace tsv::slice;

namespace tsv::slice {
int VtableChecks();  // tests/slice_vtable.cpp: compile-time checks against the SDK
}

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

bool Has(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

void Put32(std::vector<uint8_t>& b, uint32_t v) {
    const size_t at = b.size();
    b.resize(at + 4);
    std::memcpy(b.data() + at, &v, 4);
}

void Set32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    std::memcpy(b.data() + at, &v, 4);
}

struct Part {
    const char* fourcc;
    std::vector<uint8_t> data;
};

std::vector<uint8_t> Container(const std::vector<Part>& parts) {
    std::vector<uint8_t> b(32, 0);
    std::memcpy(b.data(), "DXBC", 4);
    b[20] = 1;  // version 1.0
    Set32(b, 28, static_cast<uint32_t>(parts.size()));
    const size_t table = b.size();
    b.resize(table + 4 * parts.size());
    for (size_t i = 0; i < parts.size(); ++i) {
        Set32(b, table + 4 * i, static_cast<uint32_t>(b.size()));
        const size_t at = b.size();
        b.resize(at + 4);
        std::memcpy(b.data() + at, parts[i].fourcc, 4);
        Put32(b, static_cast<uint32_t>(parts[i].data.size()));
        b.insert(b.end(), parts[i].data.begin(), parts[i].data.end());
    }
    Set32(b, 24, static_cast<uint32_t>(b.size()));
    return b;
}

struct Out {
    const char* name;
    uint32_t index, sv, reg;
    uint8_t mask;
};

// An output signature part: OSGN (24-byte elements), OSG5 (28) or OSG1 (32).
std::vector<uint8_t> Signature(const char* fourcc, const std::vector<Out>& outs) {
    const bool five = std::strcmp(fourcc, "OSG5") == 0;
    const bool one = std::strcmp(fourcc, "OSG1") == 0;
    const uint32_t stride = one ? 32 : five ? 28 : 24;
    std::vector<uint8_t> b;
    Put32(b, static_cast<uint32_t>(outs.size()));
    Put32(b, 8);
    const size_t elements = b.size();
    b.resize(elements + stride * outs.size(), 0);
    for (size_t i = 0; i < outs.size(); ++i) {
        const uint32_t nameAt = static_cast<uint32_t>(b.size());
        b.insert(b.end(), outs[i].name, outs[i].name + std::strlen(outs[i].name) + 1);
        size_t e = elements + stride * i;
        if (five || one) {
            Set32(b, e, 0);  // stream
            e += 4;
        }
        Set32(b, e, nameAt);
        Set32(b, e + 4, outs[i].index);
        Set32(b, e + 8, outs[i].sv);
        Set32(b, e + 12, 3);  // float
        Set32(b, e + 16, outs[i].reg);
        b[e + 20] = outs[i].mask;
    }
    return b;
}

std::vector<uint8_t> Version(uint32_t type, uint32_t major, uint32_t minor) {
    std::vector<uint8_t> b;
    Put32(b, (type << 16) | (major << 4) | minor);
    Put32(b, 0);
    return b;
}

const std::vector<Out> kOuts = {{"SV_Position", 0, 1, 0, 0xF},
                                {"NORMAL", 0, 0, 1, 0x7},
                                {"TEXCOORD", 0, 0, 2, 0x3}};

void TestShaders() {
    ShaderInfo s;
    const auto dxil = Container({{"DXIL", Version(1, 6, 0)}, {"OSG1", Signature("OSG1", kOuts)}});
    Check("dxil: parsed", ParseShader(dxil.data(), dxil.size(), &s));
    Check("dxil: kind", s.kind == Container::Dxil);
    Check("dxil: vs 6.0", s.programType == 1 && s.major == 6 && s.minor == 0);
    Check("dxil: 3 outputs", s.outputs == 3 && std::strcmp(s.outputPart, "OSG1") == 0);
    Check("dxil: position first", PositionOutput(s) == 0 && std::strcmp(s.out[0].name, "SV_Position") == 0);
    Check("dxil: texcoord", std::strcmp(s.out[2].name, "TEXCOORD") == 0 && s.out[2].reg == 2 &&
                                s.out[2].mask == 0x3);
    const std::string text = DescribeShader(s);
    Check("dxil: described", Has(text, "vs_6_0 DXIL") && Has(text, "OSG1 3 outputs") &&
                                 Has(text, "SV_Position0 xyzw r0") && Has(text, "TEXCOORD0 xy r2"));

    ShaderInfo d;
    const auto dxbc = Container({{"RDEF", std::vector<uint8_t>(16, 0)},
                                 {"OSGN", Signature("OSGN", kOuts)},
                                 {"SHEX", Version(1, 5, 0)},
                                 {"RTS0", std::vector<uint8_t>(24, 0)}});
    Check("dxbc: parsed", ParseShader(dxbc.data(), dxbc.size(), &d));
    Check("dxbc: kind and version", d.kind == Container::Dxbc && d.major == 5 && d.programType == 1);
    Check("dxbc: root signature inside", d.rootSignature);
    Check("dxbc: same outputs, same hash", d.outputs == 3 && d.hash == s.hash);
    Check("dxbc: described", Has(DescribeShader(d), "vs_5_0 DXBC (RTS0 inside)"));

    ShaderInfo f;
    const auto five = Container({{"SHEX", Version(1, 5, 1)}, {"OSG5", Signature("OSG5", kOuts)}});
    Check("osg5: parsed", ParseShader(five.data(), five.size(), &f) && f.outputs == 3 &&
                              std::strcmp(f.out[1].name, "NORMAL") == 0 && f.out[1].mask == 0x7);

    // A different signature hashes differently; a missing position shows.
    ShaderInfo g;
    const auto other = Container({{"DXIL", Version(1, 6, 6)},
                                  {"OSG1", Signature("OSG1", {{"TEXCOORD", 0, 0, 0, 0xF}})}});
    Check("other: parsed", ParseShader(other.data(), other.size(), &g));
    Check("other: hash differs", g.hash != s.hash);
    Check("other: no position", PositionOutput(g) < 0);

    // Not containers, and a truncated one.
    ShaderInfo n;
    const uint8_t junk[64] = {1, 2, 3};
    Check("junk: refused", !ParseShader(junk, sizeof(junk), &n) && n.kind == Container::None);
    Check("null: refused", !ParseShader(nullptr, 0, &n));
    auto cut = dxil;
    Set32(cut, 24, static_cast<uint32_t>(cut.size() + 100));
    Check("truncated: refused", !ParseShader(cut.data(), cut.size(), &n));
    auto bad = dxil;
    Set32(bad, 32, 0xFFFFFF);  // the first part's offset past the end: skipped, the rest read
    Check("bad offset: skipped", ParseShader(bad.data(), bad.size(), &n) && n.kind == Container::None &&
                                     n.outputs == 3);
}

// RTS0 data: version, params, offset, samplers, offset, flags, then the params and payloads.
std::vector<uint8_t> Rts0(uint32_t version, uint32_t flags, uint32_t constants) {
    std::vector<uint8_t> b;
    Put32(b, version);
    Put32(b, 3);
    Put32(b, 24);
    Put32(b, 1);
    Put32(b, 0);
    Put32(b, flags);
    const uint32_t payloads = 24 + 3 * 12;
    // a table, root constants, a root CBV
    Put32(b, 0); Put32(b, 0); Put32(b, payloads);
    Put32(b, 1); Put32(b, 0); Put32(b, payloads + 8);
    Put32(b, 2); Put32(b, 0); Put32(b, payloads + 20);
    Put32(b, 0); Put32(b, 0);                  // table: no ranges
    Put32(b, 0); Put32(b, 0); Put32(b, constants);
    Put32(b, 0); Put32(b, 0); Put32(b, 0);     // CBV register, space, flags (1.1)
    return b;
}

void TestRootSignatures() {
    RootSigInfo r;
    const auto blob = Container({{"RTS0", Rts0(1, 0x11, 4)}});
    Check("root: parsed", ParseRootSignature(blob.data(), blob.size(), &r));
    Check("root: counts", r.version == 1 && r.params == 3 && r.tables == 1 && r.constants == 1 &&
                              r.descriptors == 1 && r.samplers == 1);
    Check("root: 7 DWORDs", r.dwords == 7);
    Check("root: flags", r.flags == 0x11 && (r.flags & kFlagDenyGs) && (r.flags & kFlagInputLayout));
    Check("root: room", RoomForRootCbv(r));
    const std::string text = DescribeRootSig(r);
    Check("root: described", Has(text, "v1.0") && Has(text, "7 of 64 DWORDs") && Has(text, "IA|noGS") &&
                                 Has(text, "fits"));

    const auto bare = Rts0(2, 0x400, 59);  // 1 + 59 + 2 = 62: one more CBV fits exactly
    Check("root: bare RTS0", ParseRootSignature(bare.data(), bare.size(), &r) && r.version == 2 &&
                                 r.dwords == 62 && RoomForRootCbv(r));
    Check("root: heap indexed named", Has(RootFlagText(r.flags), "HEAPIDX"));
    const auto full = Rts0(2, 0, 60);  // 63
    Check("root: 63 does not fit", ParseRootSignature(full.data(), full.size(), &r) && r.dwords == 63 &&
                                       !RoomForRootCbv(r) && Has(DescribeRootSig(r), "does NOT fit"));
    auto broken = Rts0(1, 0, 4);
    Set32(broken, 24, 9);  // an unknown parameter type
    Check("root: unknown type refused", !ParseRootSignature(broken.data(), broken.size(), &r) && !r.parsed);
    const uint8_t tiny[8] = {};
    Check("root: tiny refused", !ParseRootSignature(tiny, sizeof(tiny), &r));
    Check("root: no flags", RootFlagText(0) == "none");
}

void TestMatrices() {
    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Check("matrix: identity affine", ClassifyMatrix(identity).kind == MatrixKind::Affine);
    // A turn of 90 degrees about z and a move, the move in the last column (column vectors).
    const float turn[16] = {0, -1, 0, 100, 1, 0, 0, 200, 0, 0, 1, 300, 0, 0, 0, 1};
    Check("matrix: turn affine", ClassifyMatrix(turn).kind == MatrixKind::Affine);
    // The same, the move in the last row (row vectors).
    const float rows[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 100, 200, 300, 1};
    const MatrixHit r = ClassifyMatrix(rows);
    Check("matrix: row-vector affine", r.kind == MatrixKind::Affine && r.columns);
    // An orthographic projection (a shadow cascade's), and it times the turn.
    const float ortho[16] = {2.0f / 3000, 0, 0, 0, 0, 2.0f / 3000, 0, 0, 0, 0, 1.0f / 5000, 0.5f, 0, 0, 0, 1};
    Check("matrix: ortho", ClassifyMatrix(ortho).kind == MatrixKind::Ortho);
    float vp[16] = {};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            for (int k = 0; k < 4; ++k) vp[i * 4 + j] += ortho[i * 4 + k] * turn[k * 4 + j];
        }
    }
    Check("matrix: ortho view-projection", ClassifyMatrix(vp).kind == MatrixKind::Ortho);
    // A D3D perspective (row vectors: w is the last column, 0 0 1 0).
    const float persp[16] = {1.2f, 0, 0, 0, 0, 2.1f, 0, 0, 0, 0, 1.0f, 1, 0, 0, -10, 0};
    const MatrixHit p = ClassifyMatrix(persp);
    Check("matrix: perspective", p.kind == MatrixKind::Perspective && p.columns);
    // A reverse-Z infinite one (column vectors: z row 0 0 0 near, w row 0 0 1 0), turned.
    const float reverse[16] = {1.2f, 0, 0, 0, 0, 2.1f, 0, 0, 0, 0, 0, 10, 0, 0, 1, 0};
    float rvp[16] = {};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            for (int k = 0; k < 4; ++k) rvp[i * 4 + j] += reverse[i * 4 + k] * turn[k * 4 + j];
        }
    }
    Check("matrix: reverse-Z view-projection", ClassifyMatrix(rvp).kind == MatrixKind::Perspective &&
                                                   !ClassifyMatrix(rvp).columns);
    // Junk with a unit vector where w would be is not a perspective.
    const float junk[16] = {1, 2, 3, 4, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    Check("matrix: junk with a unit w is none", ClassifyMatrix(junk).kind == MatrixKind::None);
    // Not matrices.
    float counting[16];
    for (int i = 0; i < 16; ++i) counting[i] = static_cast<float>(i + 1);
    Check("matrix: counting is none", ClassifyMatrix(counting).kind == MatrixKind::None);
    const float zeros[16] = {};
    Check("matrix: zeros are none", ClassifyMatrix(zeros).kind == MatrixKind::None);
    float nan[16];
    std::memcpy(nan, identity, sizeof(nan));
    nan[5] = std::nanf("");
    Check("matrix: NaN is none", ClassifyMatrix(nan).kind == MatrixKind::None);

    // In memory: junk, the identity at +0x10, junk, the ortho at +0x60.
    uint8_t bytes[0xC0] = {};
    std::memcpy(bytes, counting, 16);
    std::memcpy(bytes + 0x10, identity, 64);
    std::memcpy(bytes + 0x50, counting, 16);
    std::memcpy(bytes + 0x60, ortho, 64);
    FoundMatrix found[4];
    const int n = FindMatrices(bytes, sizeof(bytes), found, 4);
    Check("find: two", n == 2);
    Check("find: identity at 0x10", n >= 1 && found[0].offset == 0x10 && found[0].hit.kind == MatrixKind::Affine);
    Check("find: ortho at 0x60", n >= 2 && found[1].offset == 0x60 && found[1].hit.kind == MatrixKind::Ortho);
    Check("find: described", n >= 2 && Has(DescribeMatrix(found[1]), "+0x60 orthographic"));
    Check("find: at most", FindMatrices(bytes, sizeof(bytes), found, 1) == 1);
}

void TestPassesAndMode() {
    Check("pass: main", ClassifyPass(2560, 1440, 20) == PassClass::Main);
    Check("pass: shadow", ClassifyPass(3072, 3072, 40) == PassClass::Shadow);
    Check("pass: small square", ClassifyPass(512, 512, 40) == PassClass::Other);
    Check("pass: none", ClassifyPass(0, 0, 0) == PassClass::Unknown);

    bool later = false, unknown = false;
    Check("mode: empty is the probe", ParseMode("", &later, &unknown) == Mode::Probe && !later && !unknown);
    Check("mode: probe", ParseMode("probe\r\n") == Mode::Probe);
    Check("mode: off", ParseMode("  off ") == Mode::Off);
    Check("mode: comment", ParseMode("# off\nprobe") == Mode::Probe);
    Check("mode: stage 1 words", ParseMode("fixed", &later, &unknown) == Mode::On && !later &&
                                     ParseMode("on visual on") == Mode::On);
    Check("mode: the last mode word wins", ParseMode("on off") == Mode::Off && ParseMode("off probe") == Mode::Probe);
}

void TestVerdict() {
    Tally t;
    Check("verdict: nobody", Has(TellApart(t), "no record of his"));
    t.sites = 40;
    t.sitesDrawn = 40;
    t.drawsByAddress = 40;
    t.drawsBoth = 39;
    t.drawsByTag = 45;
    Check("verdict: both", Has(TellApart(t), "YES by the constant address, and the thread tag agrees"));
    t.drawsBoth = 5;
    Check("verdict: address only", Has(TellApart(t), "tag does not agree"));
    t.drawsByAddress = 0;
    t.drawsBoth = 0;
    Check("verdict: tag only", Has(TellApart(t), "thread tag only"));
    t.sitesDrawn = 3;
    Check("verdict: neither", Has(TellApart(t), "stop rule"));
    t.main = 12;
    t.shadow = 7;
    const std::string text = DescribeTally(t);
    Check("tally: described", Has(text, "his records 40") && Has(text, "main 12") && Has(text, "shadow 7") &&
                                  Has(text, "verdict: NO"));
}

}  // namespace

struct P3 {
    float v[3];
    operator const float*() const { return v; }
};

void TestConfig() {
    Config c = ParseConfig("");
    Check("config: empty is the probe, visual off", c.mode == Mode::Probe && !c.visual && !Active(c));
    c = ParseConfig("on");
    Check("config: on", Active(c) && !c.fixed && !c.visual && c.mushin && c.twoHand);
    Check("config: the doc's defaults", c.speed == 2500.0f && c.sweep == 120.0f && c.power == 1.0f &&
                                            c.mushinPower == 0.8f && c.across == 30.0f && c.gapMs == 400 &&
                                            c.skipBrutes && c.tell == Tell::Address);
    c = ParseConfig("fixed visual on height 110 # a comment\nspeed 3000 power 1.2 mushin off tell either gap 0");
    Check("config: words and numbers", Active(c) && c.fixed && c.visual && c.height == 110.0f &&
                                           c.speed == 3000.0f && c.power == 1.2f && !c.mushin &&
                                           c.tell == Tell::Either && c.gapMs == 0 && !c.unknown);
    c = ParseConfig("on cap on push 0.4 banana");
    Check("config: later words, unknown words", c.later && c.unknown && Active(c));
    c = ParseConfig("on visual");
    Check("config: `visual` without on/off is unknown", c.unknown && !c.visual);
    Check("config: described", DescribeConfig(ParseConfig("on")).find("visual off") != std::string::npos &&
                                   DescribeConfig(ParseConfig("")) == "probe only (stage 0)");
}

void TestPlane() {
    const float at[3] = {0, 0, 120};
    const float level[3] = {0, 100, 0}, across[3] = {100, 0, 0};  // a level swing
    Plane p = FromBlade(at, level, across);
    Check("plane: a level swing is a level plane", p.valid && std::fabs(p.n[2] - 1.0f) < 1e-5f &&
                                                       std::fabs(p.d + 120.0f) < 1e-3f);
    Check("plane: above is cut", Side(p, P3{{0, 0, 150}}) > 0.0f &&
                                     Side(p, P3{{0, 0, 90}}) < 0.0f);
    Check("plane: 90 deg to the spine", std::fabs(AngleToSpine(p) - 90.0f) < 0.01f);
    // The same swing the other way round still keeps the head's side above.
    const float back[3] = {-100, 0, 0};
    p = FromBlade(at, level, back);
    Check("plane: n points up whichever way the swing went", p.valid && p.n[2] > 0.99f);
    // A diagonal: blade along y, motion down and across at 45 deg.
    const float diag[3] = {100, 0, -100};
    p = FromBlade(at, level, diag);
    Check("plane: a 45 deg cut", p.valid && std::fabs(AngleToSpine(p) - 45.0f) < 0.1f);
    // A thrust: motion along the blade.
    const float along[3] = {0, 300, 5};
    Check("plane: a thrust has none", !FromBlade(at, level, along).valid);
    Check("plane: no motion has none", !FromBlade(at, level, P3{{0, 0, 0}}).valid);
    // Vertical: blade up, motion across: along the spine.
    p = FromBlade(at, P3{{0, 0, 100}}, across);
    Check("plane: a vertical cut is 0 deg to the spine", p.valid && AngleToSpine(p) < 0.01f);
    Check("plane: level", Level(130.0f).valid && Side(Level(130.0f), P3{{5, 5, 131}}) > 0.0f);
}

void TestGate() {
    const Config on = ParseConfig("on");
    HitFacts f;
    f.killed = true;
    f.height = 110.0f;
    f.at[2] = 110.0f;
    f.blade[1] = 100.0f;
    f.move[0] = 2000.0f;
    f.move[2] = -1000.0f;
    f.power = 1.1f;
    f.peak = 2800.0f;
    f.swept = 140.0f;
    f.twoHands = true;
    Check("gate: a hard two-handed kill across the torso", Judge(f, on).slice() &&
                                                            Judge(f, on).trigger == Trigger::TwoHands);
    Check("gate: off without `on`", Judge(f, ParseConfig("probe")).why == Why::Off);
    HitFacts g = f;
    g.killed = false;
    Check("gate: not a kill", Judge(g, on).why == Why::NotKilled);
    g = f;
    g.twoHands = false;
    Check("gate: one hand never", Judge(g, on).why == Why::OneHand);
    g.peak = 4800.0f;
    Check("gate: one hand never, however fast", Judge(g, on).why == Why::OneHand);
    g = f;
    g.peak = 2400.0f;
    Check("gate: slow", Judge(g, on).why == Why::Slow);
    g = f;
    g.swept = 100.0f;
    Check("gate: short", Judge(g, on).why == Why::Short);
    g = f;
    g.power = 0.97f;
    Check("gate: weak (the median kill)", Judge(g, on).why == Why::Weak);
    g = f;
    g.twoHands = false;
    g.peak = 0.0f;
    g.mushin = true;
    g.power = 0.9f;
    Check("gate: Mushin, one hand, slow, power 0.9", Judge(g, on).slice() && Judge(g, on).trigger == Trigger::Mushin);
    g.power = 0.5f;
    Check("gate: Mushin, too weak", Judge(g, on).why == Why::MushinWeak);
    g.power = 0.9f;
    Check("gate: Mushin off", Judge(g, ParseConfig("on mushin off")).why == Why::MushinOff);
    g = f;
    g.thrust = true;
    Check("gate: a thrust", Judge(g, on).why == Why::Thrust);
    g = f;
    g.height = 160.0f;
    Check("gate: the neck is decapitation's", Judge(g, on).why == Why::Neck);
    g.height = 60.0f;
    Check("gate: the legs", Judge(g, on).why == Why::Legs);
    g = f;
    g.blade[1] = 0.0f;
    g.blade[2] = 100.0f;  // blade up, swung across: along the spine
    g.move[2] = 0.0f;
    Check("gate: along the spine", Judge(g, on).why == Why::Along);
    g = f;
    g.brute = true;
    Check("gate: brutes skipped", Judge(g, on).why == Why::Brute);
    Check("gate: brutes cut with skip_brutes off", Judge(g, ParseConfig("on skip_brutes off")).slice());
    g = f;
    g.boss = true;
    Check("gate: bosses", Judge(g, on).why == Why::Boss);
    g = f;
    g.ally = true;
    Check("gate: allies", Judge(g, on).why == Why::Ally);
    g = f;
    g.kageKubi = true;
    Check("gate: Kage-Kubi's target", Judge(g, on).why == Why::KageKubi);
    g = f;
    g.thrust = true;
    g.twoHands = false;
    g.height = 100.0f;
    g.at[2] = 100.0f;
    const Decision fixed = Judge(g, ParseConfig("fixed"));
    Check("gate: `fixed` cuts any kill level at 120 cm above his feet",
          fixed.slice() && fixed.trigger == Trigger::Fixed && std::fabs(fixed.plane.d + 120.0f) < 1e-3f);
    Check("gate: `fixed` still skips allies", Judge(f, ParseConfig("fixed")).slice() && [&] {
        HitFacts a = f;
        a.ally = true;
        return Judge(a, ParseConfig("fixed")).why == Why::Ally;
    }());
    Check("gate: described", DescribeDecision(f, Judge(f, on)).find("sliced") != std::string::npos);
    Check("gate: the rate", Admit(1000, 0, on) && !Admit(1300, 1000, on) && Admit(1400, 1000, on));
    IsBrute("OniBruteElite") ? Check("gate: brute names", true) : Check("gate: brute names", false);
}

void TestClip() {
    // A row-vector view-projection: camera at the origin looking along +y, Z up.
    const float s = 1.5f, n = 10.0f, fz = 1e7f;
    const float V[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1};
    const float P[16] = {s, 0, 0, 0, 0, s, 0, 0, 0, 0, n / (n - fz), 1, 0, 0, -n * fz / (n - fz), 0};
    float vp[16];
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            float sum = 0;
            for (int k = 0; k < 4; ++k) sum += V[r * 4 + k] * P[k * 4 + c];
            vp[r * 4 + c] = sum;
        }
    }
    float inv[16];
    Check("clip: the reverse-Z projection inverts", Invert4(vp, inv));
    const float at[3] = {0, 300, 100}, blade[3] = {0, 50, 0}, move[3] = {100, 0, -60};
    const Plane p = FromBlade(at, blade, move);
    float clip[4];
    Check("clip: the plane in clip space", ClipPlane(vp, p, clip));
    bool agree = true;
    int checked = 0;
    for (int i = 0; i < 200; ++i) {
        const float x[3] = {-200.0f + 2.0f * i, 150.0f + 3.0f * (i % 50), -50.0f + 1.5f * i};
        float c[4];
        Project(vp, x, c);
        const float side = Side(p, x);
        if (std::fabs(side) < 0.5f) continue;
        const float dist = LowerClipDistance(clip, c);
        agree = agree && ((dist >= 0.0f) == (side < 0.0f)) && std::fabs(dist + side) < 0.01f * (1.0f + std::fabs(side));
        ++checked;
    }
    Check("clip: the GS's clip distance is the world's, negated (kept below)", agree && checked > 150);
    const float singular[16] = {};
    Check("clip: a singular matrix refused", !ClipPlane(singular, p, clip));
    Check("clip: no plane refused", !ClipPlane(vp, Plane{}, clip));
}

void TestAppendAndGs() {
    RootSigInfo r;
    r.parsed = true;
    r.version = 1;
    r.params = 5;
    r.dwords = 40;
    r.flags = kFlagDenyGs | kFlagInputLayout;
    AppendPlan a = PlanAppend(r, false);
    Check("append: fits, last, GS allowed", a.ok && a.param == 5 && a.dwordsAfter == 44 && a.clearDenyGs);
    r.dwords = 61;
    Check("append: 61 + 4 does not fit", !PlanAppend(r, false).ok);
    r.dwords = 60;
    Check("append: 60 + 4 fits exactly", PlanAppend(r, false).ok);
    Check("append: its space taken", !PlanAppend(r, true).ok);
    r.version = 3;
    Check("append: version 1.2 refused", !PlanAppend(r, false).ok);
    r.version = 2;
    r.flags = kFlagLocal;
    Check("append: a local root signature refused", !PlanAppend(r, false).ok);
    Check("append: not parsed", !PlanAppend(RootSigInfo{}, false).ok);

    ShaderInfo vs;
    vs.kind = Container::Dxbc;
    vs.programType = 1;
    std::memcpy(vs.outputPart, "OSGN", 5);
    auto add = [&](const char* name, uint32_t index, uint32_t sv, uint32_t type, uint32_t reg, uint8_t mask) {
        SigElement& e = vs.out[vs.outputs++];
        std::snprintf(e.name, sizeof(e.name), "%s", name);
        e.index = index;
        e.systemValue = sv;
        e.componentType = type;
        e.reg = reg;
        e.mask = mask;
    };
    add("TEXCOORD", 1, 0, 3, 1, 0xC);
    add("SV_Position", 0, 1, 3, 2, 0xF);
    add("TEXCOORD", 0, 0, 3, 1, 0x3);
    add("TEXCOORD", 2, 0, 1, 0, 0x1);
    Check("gs: a fine signature", GsRefusal(vs) == nullptr);
    const std::string src = GsSource(vs, false);
    Check("gs: register order (TEXCOORD2 r0, TEXCOORD0 r1.xy, TEXCOORD1 r1.zw, SV_Position r2)",
          src.find("uint e0 : TEXCOORD2;") != std::string::npos &&
              src.find("float2 e1 : TEXCOORD0;") != std::string::npos &&
              src.find("float2 e2 : TEXCOORD1;") != std::string::npos &&
              src.find("float4 e3 : SV_Position0;") != std::string::npos);
    Check("gs: clips by the position", src.find("-dot(g_plane, v[i].e3)") != std::string::npos &&
                                           src.find("space7401") != std::string::npos &&
                                           src.find("SV_ClipDistance0") != std::string::npos);
    const std::string link = GsSource(vs, true);
    Check("gs: the link test has no constants", link.find("cbuffer") == std::string::npos &&
                                                    link.find("sliceClip = 1.0") != std::string::npos);
    ShaderInfo bad = vs;
    bad.out[0].mask = 0x5;
    Check("gs: a gap in a mask refused", GsRefusal(bad) != nullptr);
    bad = vs;
    bad.out[3].systemValue = 2;
    Check("gs: clip distances already refused", GsRefusal(bad) != nullptr);
    bad = vs;
    bad.out[1].systemValue = 0;
    Check("gs: no SV_Position refused", GsRefusal(bad) != nullptr);
    bad = vs;
    bad.programType = 0;
    Check("gs: a pixel shader refused", GsRefusal(bad) != nullptr);
    bad = vs;
    std::snprintf(bad.out[0].name, sizeof(bad.out[0].name), "TEX COORD");
    Check("gs: a name HLSL cannot write refused", GsRefusal(bad) != nullptr);

    CutTally t;
    t.his = 31;
    t.cut = 20;
    t.notMain = 11;
    Check("tally: described", DescribeCutTally(t).find("his draws 31: cut 20") != std::string::npos);
}

int main() {
    Check("vtable: slots and numbers match the SDK", VtableChecks() == 1);
    TestShaders();
    TestRootSignatures();
    TestMatrices();
    TestPassesAndMode();
    TestVerdict();
    TestConfig();
    TestPlane();
    TestGate();
    TestClip();
    TestAppendAndGs();
    std::printf("slice: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
