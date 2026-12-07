// Offline checks for deaths before a ragdoll (src/game/DeathProbe.h, docs/RAGDOLL.md,
// 2026-12-06):
// 1. death_probe.txt's words and ranges (off without the file).
// 2. death_anims.txt's words (on without the file): cap, out, tag.
// 3. A killing hit's speed and out from the blade's uncapped motion (out stays 1 long).
// 4. The key joints on Jin's rig and on others; model space to the world.
// 5. The pose's motion: when it last moved, and still since.
// 6. A weapon's fall: let go, Dynamic, gravity from its vertical speed, bounces, rest.
// 7. Finding DROP_GADGET: at its place, moved (by its pattern), other bytes.
// 8. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder):
//    DROP_GADGET's bytes at its place on the pinned build and once in .text, its holder's list
//    (+0x40, +0x48) and kind (def+0x330) as the probe reads them; the motion kind's setter
//    (+0x9E4770, entity+0x300+0x3C); the hit request's setup (+0x84BA70) zeroing +0x90, and the
//    hit place (+0x859BA0) storing +0x60/+0x70/+0x80. Skipped without the exe.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "core/SigScan.h"
#include "game/DeathProbe.h"

using namespace tsv::deathprobe;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

void TestParse() {
    const Config none = Parse(false, "");
    Check("probe: off without the file", !none.on);
    const Config empty = Parse(true, "");
    Check("probe: on with an empty file", empty.on);
    Check("probe: defaults", empty.range == 1500.0f && empty.seconds == 4.0f && empty.hz == 30.0f &&
                                 empty.watch == 30.0f && empty.most == 6 && empty.writeCm == 0.0f &&
                                 empty.csv);
    const Config c = Parse(true, "# a comment\nRANGE 20 seconds 6\nhz 60 watch 90 max 3 write 20 no_csv");
    Check("probe: words", c.on && c.range == 2000.0f && c.seconds == 6.0f && c.hz == 60.0f &&
                              c.watch == 90.0f && c.most == 3 && c.writeCm == 20.0f && !c.csv);
    const Config bad = Parse(true, "range 0 seconds 100 hz 500 max 9 write -1 max x");
    Check("probe: out of range words are left", bad.on && bad.range == 1500.0f &&
                                                     bad.seconds == 4.0f && bad.hz == 30.0f &&
                                                     bad.most == 6 && bad.writeCm == 0.0f);
    Check("probe: off in the file", !Parse(true, "range 10\noff").on);
    char words[320];
    Check("probe: describes", Describe(c, words, sizeof(words)) > 0 && std::strstr(words, "write test ON"));
}

void TestAnims() {
    const Anims none = ParseAnims(false, "");
    Check("anims: on without the file", none.on && none.cap == 3000.0f && none.outSwing &&
                                            none.tag == Tag::Heavy);
    Check("anims: off", !ParseAnims(true, "off").on);
    const Anims a = ParseAnims(true, "cap 4000 out normal tag light");
    Check("anims: words", a.on && a.cap == 4000.0f && !a.outSwing && a.tag == Tag::Light);
    Check("anims: tag none", ParseAnims(true, "tag none").tag == Tag::None);
    const Anims h = ParseAnims(true, "tag 0x1EA08C9B5E44C7E2");
    Check("anims: tag by hash", h.tag == Tag::Hash && h.hash == 0x1EA08C9B5E44C7E2ull);
    const Anims h2 = ParseAnims(true, "tag 5db6b12ab2f714b7");
    Check("anims: a hash without 0x", h2.tag == Tag::Hash && h2.hash == 0x5DB6B12AB2F714B7ull);
    const Anims bad = ParseAnims(true, "cap 20 tag zz out sideways cap");
    Check("anims: bad words are left", bad.cap == 3000.0f && bad.tag == Tag::Heavy && bad.outSwing);
    char words[320];
    Check("anims: describes", DescribeAnims(a, words, sizeof(words)) > 0 && std::strstr(words, "4000"));
}

void TestShape() {
    Anims a;
    // A 4000 cm/s cut along +X, capped at 1287 by RealHit before.
    const float raw[3] = {4000.0f, 0.0f, 0.0f};
    float speed[4] = {1287.0f, 0.0f, 0.0f, 3.0f};
    float out[4] = {0.0f, 1.0f, 0.0f, 0.0f};
    Shaped s = ShapeKillingHit(a, raw, speed, out);
    Check("shape: was the old cap", Near(s.was, 1287.0f, 0.5f));
    Check("shape: now the new cap", Near(s.now, 3000.0f, 0.5f) && Near(speed[0], 3000.0f, 0.5f) &&
                                        speed[1] == 0.0f && speed[2] == 0.0f);
    Check("shape: w kept", speed[3] == 3.0f);
    Check("shape: out against the swing", s.outChanged && Near(out[0], -1.0f, 1e-5f) && out[1] == 0.0f);
    // Slower than the cap: the blade's own speed.
    const float slow[3] = {600.0f, 800.0f, 0.0f};
    float speed2[4] = {600.0f, 800.0f, 0.0f, 3.0f};
    float out2[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    s = ShapeKillingHit(a, slow, speed2, out2);
    const float len = std::sqrt(out2[0] * out2[0] + out2[1] * out2[1] + out2[2] * out2[2]);
    Check("shape: under the cap, its own speed", Near(s.now, 1000.0f, 0.5f));
    Check("shape: out 1 long", Near(len, 1.0f, 1e-5f) && Near(out2[0], -0.6f, 1e-5f) && Near(out2[1], -0.8f, 1e-5f));
    // Off, still, or not finite: as it was.
    Anims off;
    off.on = false;
    float speed3[4] = {1287.0f, 0.0f, 0.0f, 3.0f};
    float out3[4] = {0.0f, 1.0f, 0.0f, 0.0f};
    s = ShapeKillingHit(off, raw, speed3, out3);
    Check("shape: off changes nothing", speed3[0] == 1287.0f && out3[1] == 1.0f && !s.outChanged);
    const float still[3] = {0.1f, 0.0f, 0.0f};
    s = ShapeKillingHit(a, still, speed3, out3);
    Check("shape: no motion changes nothing", speed3[0] == 1287.0f && out3[1] == 1.0f);
    const float nan[3] = {NAN, 0.0f, 0.0f};
    s = ShapeKillingHit(a, nan, speed3, out3);
    Check("shape: NaN changes nothing", speed3[0] == 1287.0f && out3[1] == 1.0f);
    // The ray's normal kept with `out normal`.
    Anims normal;
    normal.outSwing = false;
    s = ShapeKillingHit(normal, raw, speed3, out3);
    Check("shape: out normal keeps the out", !s.outChanged && out3[1] == 1.0f && Near(speed3[0], 3000.0f, 0.5f));
}

void TestJoints() {
    Check("keys: Jin's pelvis", KeyIndex(655, 0) == 3);
    Check("keys: Jin's head", KeyIndex(655, 3) == 17);
    Check("keys: Jin's feet", KeyIndex(655, 6) == 597 && KeyIndex(655, 7) == 618);
    Check("keys: another rig from its root", KeyIndex(300, 0) == 0 && KeyIndex(300, kKeys - 1) == 299);
    bool inside = true;
    for (int k = 0; k < kKeys; ++k) inside = inside && KeyIndex(120, k) >= 0 && KeyIndex(120, k) < 120;
    Check("keys: inside another rig", inside);
    Check("keys: none without joints", KeyIndex(0, 0) == -1 && KeyIndex(655, kKeys) == -1);
    // A quarter turn about Z, then a move.
    const float world[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 100, 200, 300, 1};
    const float p[3] = {10.0f, 0.0f, 5.0f};
    float w[3];
    ModelToWorld(world, p, w);
    Check("model to world", Near(w[0], 100.0f, 1e-4f) && Near(w[1], 210.0f, 1e-4f) && Near(w[2], 305.0f, 1e-4f));
}

void TestMotion() {
    Motion m;
    float p[kKeys][3] = {};
    for (int i = 0; i < 30; ++i) {  // 1 s of a fall, 30 Hz
        for (int k = 0; k < kKeys; ++k) p[k][2] = 100.0f - i * 3.0f;
        m.Add(i / 30.0f, p);
    }
    for (int i = 30; i < 60; ++i) {  // then still
        m.Add(i / 30.0f, p);
    }
    Check("motion: the last move", Near(m.lastMove, 29 / 30.0f, 1e-4f));
    Check("motion: the most per sample", Near(m.most, 3.0f, 1e-4f));
    Check("motion: still since", m.StillSince(2.0f, 0.5f) && !m.StillSince(1.2f, 0.5f));
    float q[kKeys][3] = {};
    q[0][0] = NAN;
    Motion n;
    n.Add(0.0f, q);
    q[1][0] = 0.2f;  // under the threshold
    n.Add(0.1f, q);
    n.Add(0.2f, q);
    Check("motion: small and non-finite moves are not moves", n.lastMove < 0.0f && n.StillSince(1.0f, 0.5f));
}

void TestFall() {
    std::vector<WeaponSample> s;
    const float dt = 1.0f / 30.0f;
    float z = 100.0f, vz = 0.0f, t = 0.0f;
    // Held for 0.5 s, then let go and Dynamic, falls at 980, bounces at 0.3, rests.
    for (; t < 0.5f; t += dt) {
        WeaponSample x;
        x.t = t;
        x.attached = true;
        x.kind = 1;
        x.z = z;
        x.v[0] = x.v[1] = x.v[2] = 0.0f;
        x.w[0] = x.w[1] = x.w[2] = 0.0f;
        s.push_back(x);
    }
    bool bounced = false;
    int restAfter = 0;
    for (; t < 3.0f; t += dt) {
        vz -= 980.0f * dt;
        z += vz * dt;
        if (z < 0.0f) {
            z = 0.0f;
            vz = bounced ? 0.0f : -vz * 0.3f;
            bounced = true;
        }
        if (bounced && vz == 0.0f) ++restAfter;
        if (bounced && std::fabs(vz) < 40.0f && z < 2.0f) {  // settles
            vz = 0.0f;
            z = 0.0f;
        }
        WeaponSample x;
        x.t = t;
        x.attached = false;
        x.kind = 2;
        x.z = z;
        x.v[0] = 50.0f * (vz != 0.0f);
        x.v[1] = 0.0f;
        x.v[2] = vz;
        x.w[0] = 0.0f;
        x.w[1] = 4.0f * (vz != 0.0f);
        x.w[2] = 0.0f;
        s.push_back(x);
    }
    const Fall f = AnalyseFall(s.data(), static_cast<int>(s.size()));
    Check("fall: let go", Near(f.detached, 0.5f, 0.05f));
    Check("fall: Dynamic", Near(f.dynamic, 0.5f, 0.05f));
    Check("fall: gravity from the slope", std::isfinite(f.gravity) && Near(f.gravity, 980.0f, 30.0f));
    Check("fall: one bounce", f.bounces == 1);
    Check("fall: at rest", f.rest > 0.5f && f.rest < 3.0f);
    Check("fall: fell 100 cm", Near(f.drop, 100.0f, 0.5f));
    Check("fall: spin", Near(f.spin, 4.0f, 1e-4f));
    char words[300];
    Check("fall: describes", DescribeFall(f, words, sizeof(words)) > 0 && std::strstr(words, "bounce"));
    // Never let go.
    std::vector<WeaponSample> held(s.begin(), s.begin() + 10);
    const Fall h = AnalyseFall(held.data(), static_cast<int>(held.size()));
    Check("fall: held", h.detached < 0.0f && h.dynamic < 0.0f && !std::isfinite(h.gravity));
    Check("fall: held describes", DescribeFall(h, words, sizeof(words)) > 0 && std::strstr(words, "attached"));
    Check("fall: nothing", AnalyseFall(nullptr, 0).bounces == 0);
}

// A fake .text with DROP_GADGET's bytes at `at`.
std::vector<uint8_t> FakeText(uint32_t at) {
    std::vector<uint8_t> text(0x2000, 0xCC);
    tsv::sigs::Pattern p;
    tsv::sigs::Parse(kDropGadget.pattern, p);
    for (size_t i = 0; i < p.bytes.size(); ++i) text[at + i] = p.keep[i] ? p.bytes[i] : 0x11;
    return text;
}

void TestLocate() {
    const uint32_t base = kDropGadget.rva - 0x1000;  // the fake text starts here
    for (const uint32_t at : {0x1000u, 0x400u}) {
        const std::vector<uint8_t> text = FakeText(at);
        const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
            if (rva < base || rva - base + size > text.size()) return nullptr;
            return text.data() + (rva - base);
        };
        const auto find = [&](const char* pattern) -> uint32_t {
            tsv::sigs::Pattern p;
            size_t where[2] = {};
            const size_t n = tsv::sigs::Parse(pattern, p)
                                 ? tsv::sigs::FindAll(text.data(), text.size(), p, where, 1)
                                 : 0;
            return n == 1 ? base + static_cast<uint32_t>(where[0]) : 0;
        };
        const Found f = Locate(fetch, find);
        Check(at == 0x1000u ? "locate: at its place" : "locate: moved, by its pattern",
              f.dropGadget == base + at);
    }
    const std::vector<uint8_t> other(0x2000, 0xCC);
    const Found none = Locate(
        [&](uint32_t rva, size_t size) -> const uint8_t* {
            return rva >= base && rva - base + size <= other.size() ? other.data() + (rva - base) : nullptr;
        },
        [](const char*) -> uint32_t { return 0; });
    Check("locate: other bytes, not found", none.dropGadget == 0);
}

// --- The game's exe --------------------------------------------------------------------------------

struct Exe {
    std::vector<uint8_t> file;
    struct Section {
        char name[9];
        uint32_t rva, size, raw, rawSize;
    };
    std::vector<Section> sections;
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const Section& s : sections) {
            const uint32_t n = s.size < s.rawSize ? s.size : s.rawSize;
            if (rva >= s.rva && rva + size <= s.rva + n) return file.data() + s.raw + (rva - s.rva);
        }
        return nullptr;
    }
    const Section* Text() const {
        for (const Section& s : sections) {
            if (std::strcmp(s.name, ".text") == 0) return &s;
        }
        return nullptr;
    }
};

bool Load(const std::string& path, Exe& e) {
    std::ifstream f(path, std::ios::binary);
    e.file.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &e.file[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &e.file[o], 4); return v; };
    if (e.file.size() < 0x400 || e.file[0] != 'M' || e.file[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > e.file.size() || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > e.file.size()) return false;
        Exe::Section sec{};
        std::memcpy(sec.name, &e.file[s], 8);
        sec.size = u32(s + 8);
        sec.rva = u32(s + 12);
        sec.rawSize = u32(s + 16);
        sec.raw = u32(s + 20);
        e.sections.push_back(sec);
    }
    return true;
}

bool Has(const Exe& exe, uint32_t rva, const char* pattern) {
    return tsv::dismember::Matches(exe.At(rva, tsv::dismember::PatternSize(pattern)), pattern);
}

void TestGame(const std::string& path) {
    Exe exe;
    if (!Load(path, exe)) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    const Exe::Section* text = exe.Text();
    Check("exe: a .text section", text != nullptr);
    if (!text) return;
    if (exe.file.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: not the pinned build (%zu bytes)\n", exe.file.size());
        return;
    }
    const uint8_t* data = exe.At(text->rva, 1);
    const size_t size = text->size < text->rawSize ? text->size : text->rawSize;
    tsv::sigs::Pattern p;
    size_t where[2] = {};
    const size_t n = tsv::sigs::Parse(kDropGadget.pattern, p) ? tsv::sigs::FindAll(data, size, p, where, 1) : 0;
    Check("pinned: DROP_GADGET's pattern once in .text", n == 1);
    Check("pinned: at its place", n == 1 && text->rva + where[0] == kDropGadget.rva);
    const auto fetch = [&](uint32_t rva, size_t s) { return exe.At(rva, s); };
    const auto find = [&](const char*) -> uint32_t { return 0; };
    Check("pinned: Locate finds it at its place", Locate(fetch, find).dropGadget == kDropGadget.rva);
    // Its holder's list and count (rcx+0x40, +0x48) and the item's kind (def+0x330), as the hook
    // reads the holder and the probe the person's things.
    Check("pinned: DROP_GADGET walks the holder's list",
          Has(exe, kDropGadget.rva + 0x1C, "48 8B 41 40 8B FA 48 63 51 48"));
    Check("pinned: and compares the kind at def+0x330",
          Has(exe, kDropGadget.rva + 0x40, "48 8B 18 48 8B 4B 28 39 B9 30 03 00 00"));
    // The motion kind: +0x9E4770 stores edx at [rcx+0x3C], and its native adds 0x300 first.
    Check("pinned: the motion kind's setter stores +0x3C",
          Has(exe, 0x9E4770, "83 FA 03 77 ?? 48 63 41 58 44 8B 44 C1 34 89 51 3C"));
    Check("pinned: MOTION_KIND's thunk adds 0x300", Has(exe, 0xBFBFC0, "48 81 C1 00 03 00 00 E9"));
    // The hit request: the setup zeroes +0x90 (no reaction flags are set there), and the
    // place stores at, speed and out at +0x60, +0x70 and +0x80.
    Check("pinned: the request's setup zeroes +0x90",
          Has(exe, 0x84BAC1, "0F 11 81 90 00 00 00"));
    Check("pinned: the hit place stores +0x60, +0x70, +0x80",
          Has(exe, 0x859BD7, "83 09 10 0F 10 02 0F 11 41 60 41 0F 10 08 0F 11 49 70 41 0F 10 01 0F 11 81 80 00 00 00"));
}

}  // namespace

int main(int argc, char** argv) {
    TestParse();
    TestAnims();
    TestShape();
    TestJoints();
    TestMotion();
    TestFall();
    TestLocate();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        if (const char* env = std::getenv("TSUSHIMAVR_GAME_EXE")) exe = env;
    }
    if (exe.empty()) {
        exe = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S "
              "CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("death_probe_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
