// Offline checks for the peripheral cues (src/xr/PeripheralCues.h, docs/HUD-PERIPHERAL-CUES.md):
// peripheral_cues.txt's words, the way to turn toward a source (the behind rule), the amounts and
// timings of each kind, the hit from the health's drop, the merge and the priority, the shape
// handed to the vignette's shader; and the shader itself on the software device
// (render/Vignette.cpp, shaders/vignette.hlsl), as DXIL and as DXBC, against its CPU form.
//
//   build\bin\peripheral_cues_selftest.exe
//   build\bin\peripheral_cues_selftest.exe --write-previews docs\peripheral-cues
//       also draws a preview of each cue (seen, targeted, hit; left, right, behind) with the real
//       shader over a plain scene, one PNG each and a sheet of all nine.

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "render/PngWrite.h"
#include "render/ShaderSet.h"
#include "render/Vignette.h"
#include "xr/Comfort.h"
#include "xr/PeripheralCues.h"

using namespace tsv;
using cues::Kind;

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

bool Near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance; }

// --- peripheral_cues.txt -----------------------------------------------------------------------

void TestSettings() {
    const cues::Settings none = cues::Parse(false, "", false);
    Check("settings: no file, no cues", !none.on && !none.file);
    const cues::Settings shipped = cues::Parse(true, "", false);
    Check("settings: the shipped empty file, every kind", shipped.on && shipped.seen && shipped.targeted &&
                                                              shipped.hit && shipped.low && !shipped.probe);
    Check("settings: the ring and strength by default", shipped.inner == cues::kInner &&
                                                            shipped.outer == cues::kOuter && shipped.strength == 1.0f);
    Check("settings: no_peripheral_cues.txt wins", !cues::Parse(true, "", true).on);
    Check("settings: off", !cues::Parse(true, "off\n", false).on);
    const cues::Settings words = cues::Parse(true, "seen 0\ntargeted 0\nlow 0\nstrength 0.5\ninner 25 outer 60\n", false);
    Check("settings: each kind alone", words.on && !words.seen && !words.targeted && words.hit && !words.low);
    Check("settings: strength and ring", Near(words.strength, 0.5f) && words.inner == 25.0f && words.outer == 60.0f);
    Check("settings: a bare word brings a kind back", cues::Parse(true, "seen 0 seen", false).seen);
    Check("settings: every kind 0 is none", !cues::Parse(true, "seen 0 targeted 0 hit 0 low 0", false).on);
    Check("settings: strength 0 is none", !cues::Parse(true, "strength 0", false).on);
    Check("settings: strength clamped", cues::Parse(true, "strength 7", false).strength == 1.0f);
    const cues::Settings ring = cues::Parse(true, "inner 70 outer 20", false);
    Check("settings: the outer edge stays outside the inner", ring.outer >= ring.inner + 5.0f);
    const cues::Settings probe = cues::Parse(true, "probe\nwobble\n", false);
    Check("settings: probe, and words not understood", probe.on && probe.probe && probe.unknown == 1);
    Check("settings: Same", cues::Same(shipped, cues::Parse(true, "on\n", false)) && !cues::Same(shipped, words));
}

// --- The way to turn ------------------------------------------------------------------------------

void TestWays() {
    cues::Way w[2];
    Check("ways: left", cues::Ways(-300.0f, 0.0f, 200.0f, w) == 1 && Near(w[0].x, -1.0f) && Near(w[0].y, 0.0f));
    Check("ways: right and up", cues::Ways(300.0f, 300.0f, 200.0f, w) == 1 && w[0].x > 0.6f && w[0].y > 0.6f);
    Check("ways: behind, straight: two half lobes, low left and low right",
          cues::Ways(0.0f, 0.0f, -500.0f, w) == 2 && w[0].x < -0.8f && w[1].x > 0.8f && w[0].y < 0.0f &&
              w[1].y < 0.0f && Near(w[0].weight, 0.5f) && Near(w[1].weight, 0.5f));
    Check("ways: behind and high is not above",
          cues::Ways(80.0f, 400.0f, -500.0f, w) == 1 && std::fabs(w[0].x) > std::fabs(w[0].y) * 0.9f);
    Check("ways: behind a little right is pushed to the right",
          cues::Ways(60.0f, 0.0f, -500.0f, w) == 1 && Near(w[0].x, 1.0f));
    Check("ways: dead ahead is the bottom of the rim", cues::Ways(0.0f, 0.0f, 500.0f, w) == 1 && Near(w[0].y, -1.0f));
    Check("ways: not finite", cues::Ways(NAN, 0.0f, 1.0f, w) == 0);
    float right = 0.0f, up = 0.0f;
    cues::Bearing(-100.0f, 0.0f, 100.0f, &right, &up);
    Check("bearing: 45 left", Near(right, -45.0f, 0.01f) && Near(up, 0.0f));
    cues::Bearing(0.0f, -100.0f, -100.0f, &right, &up);
    Check("bearing: behind and below", Near(std::fabs(right), 180.0f, 0.01f) && Near(up, -45.0f, 0.01f));
}

// --- The amounts --------------------------------------------------------------------------------

void TestAmounts() {
    Check("envelope: 0 before, rises, holds, ends", cues::Envelope(-1.0f, 60, 150, 1000) == 0.0f &&
                                                        cues::Envelope(30.0f, 60, 150, 1000) > 0.3f &&
                                                        cues::Envelope(100.0f, 60, 150, 1000) == 1.0f &&
                                                        cues::Envelope(1000.0f, 60, 150, 1000) == 0.0f);
    Check("seen: nothing under 0.15", cues::SeenAlpha(0.1f) == 0.0f);
    Check("seen: 0.12 + 0.28 x meter", Near(cues::SeenAlpha(0.5f), 0.26f) && Near(cues::SeenAlpha(1.0f), 0.40f));
    float c[3];
    cues::SeenColour(0.2f, c);
    Check("seen: white while low", Near(c[2], cues::kWhite[2]));
    cues::SeenColour(1.0f, c);
    Check("seen: yellow when full", Near(c[2], cues::kYellow[2]) && Near(c[1], cues::kYellow[1]));
    Check("arrow: grows over the last second", cues::ArrowAlpha(1.5f) == 0.0f && Near(cues::ArrowAlpha(0.5f), 0.225f) &&
                                                   Near(cues::ArrowAlpha(0.0f), 0.45f));
    Check("blood: a light hit at full health", Near(cues::BloodStrength(5.0f, 200.0f, 1.0f), 0.35f));
    Check("blood: a heavy hit", Near(cues::BloodStrength(60.0f, 200.0f, 1.0f), 1.0f));
    Check("blood: stronger at low health", cues::BloodStrength(5.0f, 200.0f, 0.1f) > cues::BloodStrength(5.0f, 200.0f, 0.9f));
    Check("blood: none without damage", cues::BloodStrength(0.0f, 200.0f, 0.5f) == 0.0f);
    Check("low: none above 30 %", cues::LowAmount(0.5f, 1234) == 0.0f && cues::LowAmount(0.0f, 1234) == 0.0f);
    float most = 0.0f, least = 1.0f;
    for (uint64_t ms = 0; ms < 2500; ms += 10) {
        const float a = cues::LowAmount(0.05f, ms);
        most = std::fmax(most, a);
        least = std::fmin(least, a);
    }
    Check("low: beats, never over 0.3", most <= cues::kLowMost + 1e-4f && most > least + 0.05f);
    // The beat is slow: at most one rise a second (kLowHz under 1 Hz, the comfort's 2 Hz).
    Check("low: at most 1 Hz", cues::kLowHz <= 1.0f);
    Check("low: stronger lower", cues::LowAmount(0.05f, 0) > cues::LowAmount(0.25f, 0));
}

// --- The hit, from the health's drop ---------------------------------------------------------

void TestHits() {
    cues::HitTracker hits;
    uint64_t now = 1000;
    Check("hit: the first read starts nothing", !hits.Update(true, 200.0f, 200.0f, now).started);
    // One hit of the log (2026-12-16 09:05:50.978): the damage step 20 times over about 0.5 s.
    int starts = 0, grows = 0;
    float health = 200.0f;
    cues::HitEvent last;
    for (int i = 0; i < 20; ++i) {
        now += 27;
        health -= 2.3f;
        last = hits.Update(true, health, 200.0f, now);
        starts += last.started ? 1 : 0;
        grows += last.grew ? 1 : 0;
    }
    Check("hit: twenty steps are one hit", starts == 1 && grows == 19);
    Check("hit: its damage summed", Near(last.damage, 46.0f, 0.05f));
    Check("hit: its strength from the whole of it", Near(last.strength, cues::BloodStrength(46.0f, 200.0f, health / 200.0f)));
    now += 800;
    Check("hit: a second one later", hits.Update(true, health - 10.0f, 200.0f, now).started);
    health -= 10.0f;
    now += 900;
    Check("hit: a heal is no hit", !hits.Update(true, health + 50.0f, 200.0f, now).started);
    Check("hit: unread forgets", !hits.Update(false, 0.0f, 0.0f, now + 10).started &&
                                     !hits.Update(true, 10.0f, 200.0f, now + 20).started);
}

// --- The sources over time --------------------------------------------------------------------

float Sum(const cues::Lobe* lobes, int n, Kind kind) {
    float a = 0.0f;
    for (int i = 0; i < n; ++i) a += lobes[i].kind == kind ? lobes[i].amount : 0.0f;
    return a;
}

void TestEngine() {
    const cues::Settings s = cues::Parse(true, "", false);
    cues::Lobe lobes[64];
    bool started = false;
    // Seen: a guard on the right filling his meter.
    {
        cues::Engine e;
        uint64_t now = 5000;
        cues::Observation o;
        o.kind = Kind::Seen;
        o.key = 0xA1;
        o.x = 800.0f;
        o.z = 400.0f;
        o.value = 0.4f;
        Check("engine: a seen glow starts", e.Observe(o, now, &started) == Kind::Seen && started);
        for (int i = 0; i < 40; ++i) {
            now += 11;
            o.value += 0.01f;
            e.Observe(o, now, &started);
            Check("engine: once", !started);
        }
        int n = e.Lobes(now, s, lobes, 64);
        Check("engine: the glow follows the meter", n == 1 && Near(lobes[0].amount, cues::SeenAlpha(o.value), 0.02f));
        Check("engine: on the right", lobes[0].x > 0.99f);
        // Stops filling: held 300 ms, then out in 800 ms.
        n = e.Lobes(now + 250, s, lobes, 64);
        Check("engine: held after the last fill", n == 1 && lobes[0].amount > 0.2f);
        n = e.Lobes(now + 700, s, lobes, 64);
        Check("engine: fading", n == 1 && lobes[0].amount < 0.25f && lobes[0].amount > 0.0f);
        n = e.Lobes(now + 1200, s, lobes, 64);
        Check("engine: gone", n == 0 && e.Active() == 0);
        // Spotted: the meter full, a flash, then his glow ends.
        now += 2000;
        o.value = 0.9f;
        e.Observe(o, now, &started);
        Check("engine: filling again starts a glow", started);
        now += 20;
        o.value = 1.0f;
        Check("engine: spotted", e.Observe(o, now, &started) == Kind::Spotted && started);
        n = e.Lobes(now + 100, s, lobes, 64);
        Check("engine: the flash", Sum(lobes, n, Kind::Spotted) > 0.4f);
        for (int i = 0; i < 60; ++i) {
            now += 11;
            e.Observe(o, now, &started);
            Check("engine: spotted once", !started);
        }
        n = e.Lobes(now, s, lobes, 64);
        Check("engine: after the flash his glow ends", Sum(lobes, n, Kind::Spotted) == 0.0f && Sum(lobes, n, Kind::Seen) < 0.05f);
    }
    // Targeted: one pulse per attack.
    {
        cues::Engine e;
        uint64_t now = 9000;
        cues::Observation o;
        o.kind = Kind::Targeted;
        o.key = 0xB2;
        o.x = -500.0f;
        o.z = -300.0f;
        e.Observe(o, now, &started);
        Check("engine: an attack's pulse", started);
        float peak = 0.0f;
        int pulses = 1;
        for (int i = 0; i < 150; ++i) {  // in the ring for 1.65 s
            now += 11;
            e.Observe(o, now, &started);
            pulses += started ? 1 : 0;
            const int n = e.Lobes(now, s, lobes, 64);
            peak = std::fmax(peak, Sum(lobes, n, Kind::Targeted));
        }
        Check("engine: one pulse however long it is in the ring", pulses == 1);
        Check("engine: its peak", Near(peak, cues::kTargetedAlpha, 0.01f));
        int n = e.Lobes(now, s, lobes, 64);
        Check("engine: held no longer than 0.7 s", Sum(lobes, n, Kind::Targeted) == 0.0f);
        o.edge = true;  // a hit window opens: a new attack
        e.Observe(o, now + 11, &started);
        Check("engine: a new attack by the same enemy pulses again", started);
        // A window right after that pulse's end: too soon (2 Hz at most).
        for (int i = 0; i < 70; ++i) {
            now += 11;
            o.edge = false;
            e.Observe(o, now, &started);
            e.Lobes(now, s, lobes, 64);
        }
        o.edge = true;
        e.Observe(o, now, &started);
        Check("engine: not again within the rearm", !started);
        n = e.Lobes(now + 30, s, lobes, 64);
        Check("engine: from the left and behind, pushed to the side", n == 1 && lobes[0].x < -0.8f);
    }
    // Arrows: grow as they near.
    {
        cues::Engine e;
        uint64_t now = 20000;
        cues::Observation o;
        o.kind = Kind::Arrow;
        o.key = 0xC3;
        o.x = 100.0f;
        o.z = 3000.0f;
        o.value = 0.8f;
        e.Observe(o, now, &started);
        Check("engine: an arrow", started);
        int n = e.Lobes(now, s, lobes, 64);
        const float early = Sum(lobes, n, Kind::Arrow);
        o.value = 0.2f;
        e.Observe(o, now + 600, &started);
        n = e.Lobes(now + 600, s, lobes, 64);
        Check("engine: stronger as it nears", Sum(lobes, n, Kind::Arrow) > early && !started);
        n = e.Lobes(now + 600 + 300, s, lobes, 64);
        Check("engine: gone after it lands", n == 0);
    }
    // Hit: blood, about a second.
    {
        cues::Engine e;
        uint64_t now = 30000;
        cues::Observation o;
        o.kind = Kind::Hit;
        o.key = 7;
        o.x = -300.0f;
        o.z = 100.0f;
        o.value = 0.8f;
        e.Observe(o, now, &started);
        Check("engine: a hit only by its start", !started && e.Active() == 0);
        o.edge = true;
        e.Observe(o, now, &started);
        Check("engine: a hit", started);
        int n = e.Lobes(now + 150, s, lobes, 64);
        Check("engine: the blood's peak", n == 1 && Near(lobes[0].amount, 0.55f * 0.8f, 0.01f) && lobes[0].seed > 0.0f &&
                                              lobes[0].x < -0.99f);
        n = e.Lobes(now + 600, s, lobes, 64);
        Check("engine: fading, creeping inward", n == 1 && lobes[0].amount < 0.4f && lobes[0].creep > 0.5f);
        n = e.Lobes(now + 1000, s, lobes, 64);
        Check("engine: gone at 1 s", n == 0);
        // No attacker read: both sides.
        o.key = 8;
        o.known = false;
        e.Observe(o, now + 2000, &started);
        n = e.Lobes(now + 2150, s, lobes, 64);
        Check("engine: no attacker, both sides", n == 2 && lobes[0].x * lobes[1].x < 0.0f);
        // A heavy hit at low health: wider, the alpha still at most 0.55.
        o.key = 9;
        o.known = true;
        o.value = 1.5f;
        e.Observe(o, now + 4000, &started);
        n = e.Lobes(now + 4150, s, lobes, 64);
        Check("engine: low health widens, alpha capped", n == 1 && lobes[0].width > cues::kHitWidth &&
                                                              lobes[0].amount <= cues::kMostAlpha + 1e-6f);
    }
    // The settings' kinds and strength.
    {
        cues::Engine e;
        cues::Observation o;
        o.kind = Kind::Targeted;
        o.key = 1;
        o.x = 100.0f;
        o.z = 100.0f;
        e.Observe(o, 100, &started);
        e.Observe(o, 200, &started);
        Check("engine: targeted 0", e.Lobes(250, cues::Parse(true, "targeted 0", false), lobes, 64) == 0);
        e.Observe(o, 255, &started);
        const int n = e.Lobes(260, cues::Parse(true, "strength 0.5", false), lobes, 64);
        Check("engine: strength", n == 1 && Near(lobes[0].amount, 0.5f * cues::kTargetedAlpha, 0.01f));
    }
}

// --- The merge and the priority ------------------------------------------------------------

cues::Lobe Make(Kind kind, float deg, float amount) {
    cues::Lobe l;
    l.kind = kind;
    l.x = std::cos(deg * cues::kDeg);
    l.y = std::sin(deg * cues::kDeg);
    l.amount = amount;
    return l;
}

void TestResolve() {
    cues::Lobe in[8] = {Make(Kind::Seen, 0.0f, 0.3f), Make(Kind::Hit, 10.0f, 0.2f)};
    cues::Resolved r = cues::Resolve(in, 2);
    Check("merge: within 25 deg, one lobe", r.count == 1 && r.merged == 1);
    Check("merge: the stronger's kind, the larger amount", r.lobe[0].kind == Kind::Hit && Near(r.lobe[0].amount, 0.3f));
    in[1] = Make(Kind::Hit, 40.0f, 0.2f);
    r = cues::Resolve(in, 2);
    Check("merge: apart, two", r.count == 2 && r.merged == 0);
    cues::Lobe six[6] = {Make(Kind::Seen, 0.0f, 0.4f),    Make(Kind::Seen, 60.0f, 0.4f),
                         Make(Kind::Targeted, 120.0f, 0.1f), Make(Kind::Hit, 180.0f, 0.1f),
                         Make(Kind::Arrow, 240.0f, 0.1f), Make(Kind::Seen, 300.0f, 0.2f)};
    r = cues::Resolve(six, 6);
    Check("priority: four kept, two left out", r.count == 4 && r.dropped == 2);
    bool hit = false, targeted = false, arrow = false;
    for (int i = 0; i < r.count; ++i) {
        hit = hit || r.lobe[i].kind == Kind::Hit;
        targeted = targeted || r.lobe[i].kind == Kind::Targeted;
        arrow = arrow || r.lobe[i].kind == Kind::Arrow;
    }
    Check("priority: hit, targeted and arrows before seen", hit && targeted && arrow && r.lobe[0].kind == Kind::Hit);
    Check("merge: nothing from nothing", cues::Resolve(six, 0).count == 0);
}

// --- The shape, and the shader on the CPU ------------------------------------------------------

comfort::Shape Example(float low = 0.0f) {
    const cues::Settings s = cues::Parse(true, "", false);
    cues::Lobe in[2] = {Make(Kind::Seen, 0.0f, 0.4f), Make(Kind::Hit, 180.0f, 0.55f)};
    for (float& c : in[0].colour) c = 1.0f;
    in[0].colour[2] = 0.15f;
    in[1].colour[0] = cues::kBlood[0];
    in[1].colour[1] = cues::kBlood[1];
    in[1].colour[2] = cues::kBlood[2];
    in[1].seed = 3.3f;
    in[1].width = cues::kHitWidth;
    in[1].creep = 1.0f;
    return cues::Apply(comfort::ShapeFor(comfort::Strength::Off, 0.0f, 0.0f), cues::Resolve(in, 2), low, s);
}

void TestShape() {
    const comfort::Shape none = cues::Apply(comfort::ShapeFor(comfort::Strength::Off, 0.0f, 0.0f),
                                            cues::Resolved(), 0.0f, cues::Parse(true, "", false));
    Check("shape: nothing, nothing drawn", !none.draw);
    const comfort::Shape shape = Example();
    Check("shape: drawn", shape.draw && shape.cue[0][3] > 0.0f && shape.cue[2][3] == 0.0f);
    // The hit comes first (the priority), the seen glow after it.
    Check("shape: the blood's inset", shape.cue[0][7] > 0.0f && shape.cueInset[0] > 0.0f && shape.cueInset[1] == 0.0f);
    float rgb[3], a = 0.0f;
    float most = 0.0f;
    bool middleClear = true;
    for (int deg = 0; deg < 360; deg += 5) {
        // Under 80 degrees: past it the comfort vignette's open ring starts (Comfort.h kOpenInner).
        for (float off = 0.0f; off < 79.0f; off += 2.5f) {
            const float t = std::tan(off * cues::kDeg);
            cues::Draw(shape, t * std::cos(deg * cues::kDeg), t * std::sin(deg * cues::kDeg), rgb, &a);
            most = std::fmax(most, a);
            if (off < cues::kInner) middleClear = middleClear && a == 0.0f;
        }
    }
    Check("draw: nothing inside 30 deg", middleClear);
    Check("draw: never over 0.55", most <= cues::kMostAlpha + 1e-4f && most > 0.3f);
    if (!(most <= cues::kMostAlpha + 1e-4f && most > 0.3f)) std::printf("  most %.4f\n", most);
    const float edge = std::tan(60.0f * cues::kDeg);
    cues::Draw(shape, edge, 0.0f, rgb, &a);
    Check("draw: the seen lobe on the right, yellow", a > 0.3f && rgb[0] > 0.9f && rgb[2] < 0.3f);
    cues::Draw(shape, 0.0f, edge, rgb, &a);
    Check("draw: nothing straight up", a == 0.0f);
    float blood = 0.0f, gaps = 1.0f;
    for (float v = -0.3f; v <= 0.3f; v += 0.01f) {
        cues::Draw(shape, -edge, v, rgb, &a);
        blood = std::fmax(blood, a);
        gaps = std::fmin(gaps, a);
        Check("draw: the blood is red", a == 0.0f || (rgb[0] > rgb[1] * 4.0f && rgb[0] <= cues::kBlood[0] + 1e-4f));
    }
    Check("draw: the blood is patchy", blood > 0.3f && gaps < blood * 0.7f);
    // The low-health band: all round, only far out.
    const comfort::Shape low = Example(0.3f);
    cues::Draw(low, 0.0f, std::tan(62.0f * cues::kDeg), rgb, &a);
    Check("draw: the low band all round", a > 0.25f && rgb[0] > rgb[1]);
    cues::Draw(low, 0.0f, std::tan(38.0f * cues::kDeg), rgb, &a);
    Check("draw: the low band only far out", a == 0.0f);
    // Under the cues, the vignette and the sting stay as they were.
    const comfort::Shape plain = comfort::ShapeFor(comfort::Strength::High, 1.0f, 0.0f);
    cues::Draw(plain, 0.5f, 0.2f, rgb, &a);
    Check("draw: the vignette as DarknessAt says", Near(a, comfort::DarknessAt(plain, 0.5f, 0.2f), 1e-4f));
}

// --- The shader on the software device --------------------------------------------------------

bool Render(const vignette::Frustum& frustum, const comfort::Shape& shape, UINT width, UINT height,
            const float clear[4], bool dxbcToo, std::vector<uint8_t>* out) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("FAIL draw: no software device\n");
        return false;
    }
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    if (dxbcToo) {
        // The DXBC form, as a device that refuses the DXIL gets it (render/ShaderSet.h).
        D3D12_ROOT_PARAMETER parameter{};
        parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        parameter.Constants.Num32BitValues = vignette::kConstants;
        D3D12_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.NumParameters = 1;
        rootDesc.pParameters = &parameter;
        ID3DBlob* blob = nullptr;
        ID3D12RootSignature* root = nullptr;
        const bool rooted =
            SUCCEEDED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr)) &&
            SUCCEEDED(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root)));
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = root;
        desc.SampleMask = UINT_MAX;
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = format;
        desc.SampleDesc = {1, 0};
        ID3D12PipelineState* pso = nullptr;
        const char* step = "";
        const HRESULT hr = rooted ? shaders::CreatePipelineAs(device, desc, "vignette", shaders::Kind::Dxbc, &pso, &step)
                                  : E_FAIL;
        Check("draw: the DXBC form compiles and makes a pipeline", SUCCEEDED(hr) && pso);
        if (FAILED(hr)) std::printf("  DXBC: %s failed (0x%08X)\n", step, static_cast<unsigned>(hr));
        if (pso) pso->Release();
    }
    vignette::Error error;
    if (!vignette::Initialize(device, format, &error)) {
        std::printf("FAIL draw: %s failed (0x%08X)\n", error.step, static_cast<unsigned>(error.result));
        return false;
    }
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Fence* fence = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, back{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC image{};
    image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    image.Width = width;
    image.Height = height;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = format;
    image.SampleDesc = {1, 0};
    image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clearValue{format, {clear[0], clear[1], clear[2], clear[3]}};
    const UINT pitch = (width * 4 + 255) & ~255u;
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(pitch) * height;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr, IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                               &clearValue, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("FAIL draw: could not set up the test\n");
        return false;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    const D3D12_VIEWPORT viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
    const D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->ClearRenderTargetView(rtv, clear, 0, nullptr);
    vignette::Draw(list, frustum, shape);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = target;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = readback;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {format, width, height, 1, pitch};
    from.pResource = target;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    bool ok = SUCCEEDED(list->Close());
    ID3D12CommandList* lists[] = {list};
    queue->ExecuteCommandLists(1, lists);
    ok = ok && SUCCEEDED(queue->Signal(fence, 1));
    ok = ok && SUCCEEDED(fence->SetEventOnCompletion(1, nullptr));  // waits
    ok = ok && SUCCEEDED(device->GetDeviceRemovedReason());
    void* data = nullptr;
    ok = ok && SUCCEEDED(readback->Map(0, nullptr, &data));
    if (ok) {
        out->resize(static_cast<size_t>(width) * 4 * height);
        for (UINT y = 0; y < height; ++y) {
            std::memcpy(out->data() + static_cast<size_t>(y) * width * 4,
                        static_cast<const uint8_t*>(data) + static_cast<size_t>(y) * pitch, width * 4);
        }
        readback->Unmap(0, nullptr);
    } else {
        std::printf("FAIL draw: the device did not finish\n");
    }
    vignette::Stop();
    return ok;  // the process ends soon, so the rest is left to it
}

// The tangents of a pixel's centre in a frustum.
void PixelTangents(const vignette::Frustum& f, UINT x, UINT y, UINT w, UINT h, float* tx, float* ty) {
    const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(w);
    const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
    *tx = f.left + (f.right - f.left) * u;
    *ty = f.up + (f.down - f.up) * v;
}

void TestDraw() {
    const float t = std::tan(50.0f * cues::kDeg);
    const vignette::Frustum square{-t, t, t, -t};
    constexpr UINT kSize = 128;
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const comfort::Shape shape = Example(0.25f);
    std::vector<uint8_t> image;
    if (!Render(square, shape, kSize, kSize, white, true, &image)) {
        Check("draw: cues", false);
        return;
    }
    const auto at = [&](UINT x, UINT y, int c) { return static_cast<int>(image[(y * kSize + x) * 4 + c]); };
    Check("draw: the middle stays clear", at(kSize / 2, kSize / 2, 0) == 255 && at(kSize / 2, kSize / 2, 2) == 255);
    Check("draw: the right edge yellow (blue taken out)", at(kSize - 2, kSize / 2, 2) < 200 &&
                                                              at(kSize - 2, kSize / 2, 0) > at(kSize - 2, kSize / 2, 2) + 40);
    Check("draw: the left edge red", at(1, kSize / 2, 1) < 230 && at(1, kSize / 2, 0) > at(1, kSize / 2, 1) + 20);
    Check("draw: the image's alpha stays", at(1, kSize / 2, 3) == 255);
    // As PeripheralCues.h Draw says, pixel by pixel (the blood's sines a little looser).
    int worst = 0, worstBlood = 0, compared = 0;
    for (UINT y = 2; y < kSize; y += 7) {
        for (UINT x = 1; x < kSize; x += 5) {
            float tx = 0.0f, ty = 0.0f, rgb[3], a = 0.0f;
            PixelTangents(square, x, y, kSize, kSize, &tx, &ty);
            cues::Draw(shape, tx, ty, rgb, &a);
            for (int c = 0; c < 3; ++c) {
                const float expected = 255.0f * (rgb[c] * a + (1.0f - a));
                const int off = static_cast<int>(std::fabs(expected - static_cast<float>(at(x, y, c))) + 0.5f);
                if (tx < 0.0f) {
                    worstBlood = off > worstBlood ? off : worstBlood;
                } else {
                    worst = off > worst ? off : worst;
                }
            }
            ++compared;
        }
    }
    Check("draw: the shader as Draw says", worst <= 3 && compared > 300);
    Check("draw: the blood as Draw says", worstBlood <= 8);
    if (worst > 3 || worstBlood > 8) std::printf("  worst %d, the blood's %d\n", worst, worstBlood);
    // An asymmetric eye: the same direction gives the same cue, wherever it is in the image.
    const vignette::Frustum eye{-std::tan(55.0f * cues::kDeg), std::tan(40.0f * cues::kDeg), t, -t};
    std::vector<uint8_t> left;
    if (Render(eye, shape, kSize, kSize, white, false, &left)) {
        // Straight right at 38 degrees: a column of each image.
        const float want = std::tan(38.0f * cues::kDeg);
        const UINT xs = static_cast<UINT>((want - square.left) / (square.right - square.left) * kSize);
        const UINT xe = static_cast<UINT>((want - eye.left) / (eye.right - eye.left) * kSize);
        const int a = image[((kSize / 2) * kSize + xs) * 4 + 2];
        const int b = left[((kSize / 2) * kSize + xe) * 4 + 2];
        Check("draw: both eyes the same toward the same direction", std::abs(a - b) <= 6);
    } else {
        Check("draw: asymmetric", false);
    }
    // No cues: nothing changes.
    std::vector<uint8_t> rest;
    comfort::Shape quiet = cues::Apply(comfort::ShapeFor(comfort::Strength::Off, 0.0f, 0.0f), cues::Resolved(), 0.0f,
                                       cues::Parse(true, "", false));
    quiet.draw = true;  // drawn anyway: all its constants say nothing
    if (Render(square, quiet, kSize, kSize, white, false, &rest)) {
        bool same = true;
        for (uint8_t v : rest) same = same && v == 255;
        Check("draw: no cues change nothing", same);
    } else {
        Check("draw: rest", false);
    }
    Check("draw: 60 root constants, under the 64 allowed", vignette::kConstants == 60);
    Check("draw: the build has its DXIL", shaders::HasDxil("vignette"));
}

// --- The previews ----------------------------------------------------------------------------

// A 5 x 7 font for the labels: the letters they use.
const uint8_t* Glyph(char c) {
    static const uint8_t kA[7] = {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    static const uint8_t kB[7] = {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
    static const uint8_t kD[7] = {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E};
    static const uint8_t kE[7] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
    static const uint8_t kF[7] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
    static const uint8_t kG[7] = {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F};
    static const uint8_t kH[7] = {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    static const uint8_t kI[7] = {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E};
    static const uint8_t kL[7] = {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
    static const uint8_t kN[7] = {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
    static const uint8_t kR[7] = {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
    static const uint8_t kS[7] = {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
    static const uint8_t kT[7] = {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
    static const uint8_t kDash[7] = {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
    switch (c) {
        case 'A': return kA;
        case 'B': return kB;
        case 'D': return kD;
        case 'E': return kE;
        case 'F': return kF;
        case 'G': return kG;
        case 'H': return kH;
        case 'I': return kI;
        case 'L': return kL;
        case 'N': return kN;
        case 'R': return kR;
        case 'S': return kS;
        case 'T': return kT;
        case '-': return kDash;
        default: return nullptr;
    }
}

struct Picture {
    UINT w = 0, h = 0;
    std::vector<float> rgb;  // 0 to 1
    float* At(UINT x, UINT y) { return &rgb[(static_cast<size_t>(y) * w + x) * 3]; }
};

void Label(Picture& p, UINT x0, UINT y0, const char* text, int scale) {
    for (const char* c = text; *c; ++c, x0 += 6 * scale) {
        const uint8_t* g = Glyph(*c);
        if (!g) continue;
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (!(g[row] & (0x10 >> col))) continue;
                for (int dy = -1; dy <= scale; ++dy) {  // a dark outline under it
                    for (int dx = -1; dx <= scale; ++dx) {
                        const UINT x = x0 + col * scale + dx, y = y0 + row * scale + dy;
                        if (x >= p.w || y >= p.h) continue;
                        float* px = p.At(x, y);
                        const bool core = dx >= 0 && dy >= 0 && dx < scale && dy < scale;
                        if (core) {
                            px[0] = px[1] = px[2] = 1.0f;
                        } else if (px[0] + px[1] + px[2] < 2.9f) {
                            px[0] *= 0.2f;
                            px[1] *= 0.2f;
                            px[2] *= 0.2f;
                        }
                    }
                }
            }
        }
    }
}

// A plain scene to see the cues over: a sky, a horizon, a field, a few dark shapes.
Picture Scene(UINT size) {
    Picture p;
    p.w = p.h = size;
    p.rgb.resize(static_cast<size_t>(size) * size * 3);
    for (UINT y = 0; y < size; ++y) {
        const float v = static_cast<float>(y) / size;
        for (UINT x = 0; x < size; ++x) {
            const float u = static_cast<float>(x) / size;
            float* px = p.At(x, y);
            const float horizon = 0.55f + 0.03f * std::sin(u * 9.0f);
            if (v < horizon) {
                const float k = v / horizon;
                px[0] = 0.45f + 0.35f * k;
                px[1] = 0.55f + 0.25f * k;
                px[2] = 0.72f + 0.05f * k;
                // Trees on the horizon.
                const float tree = horizon - 0.05f - 0.04f * std::fabs(std::sin(u * 31.0f));
                if (v > tree && std::sin(u * 31.0f) > -0.2f) {
                    px[0] = 0.16f;
                    px[1] = 0.22f;
                    px[2] = 0.16f;
                }
            } else {
                const float k = (v - horizon) / (1.0f - horizon);
                px[0] = 0.42f - 0.18f * k + 0.03f * std::sin(u * 70.0f + v * 40.0f);
                px[1] = 0.48f - 0.20f * k + 0.03f * std::sin(u * 70.0f + v * 40.0f);
                px[2] = 0.26f - 0.12f * k;
            }
        }
    }
    return p;
}

bool SavePng(const Picture& p, const std::string& path) {
    std::vector<uint8_t> rgba(static_cast<size_t>(p.w) * p.h * 4);
    for (size_t i = 0; i < static_cast<size_t>(p.w) * p.h; ++i) {
        for (int c = 0; c < 3; ++c) {
            const float v = std::fmin(std::fmax(p.rgb[i * 3 + c], 0.0f), 1.0f);
            rgba[i * 4 + c] = static_cast<uint8_t>(std::pow(v, 1.0f / 1.0f) * 255.0f + 0.5f);
        }
        rgba[i * 4 + 3] = 255;
    }
    const std::vector<uint8_t> png = png::Encode(rgba.data(), p.w, p.h, static_cast<size_t>(p.w) * 4);
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return file.good();
}

// One cue at its strongest moment, through the engine as the game feeds it.
comfort::Shape Moment(Kind kind, float x, float z) {
    const cues::Settings s = cues::Parse(true, "", false);
    cues::Engine e;
    bool started = false;
    uint64_t now = 100000;
    cues::Observation o;
    o.kind = kind;
    o.key = 0x51;
    o.x = x;
    o.y = 0.0f;
    o.z = z;
    if (kind == Kind::Seen) {
        o.value = 0.55f;
        for (int i = 0; i < 60; ++i, now += 11) {
            o.value += 0.004f;  // filling
            e.Observe(o, now, &started);
        }
    } else if (kind == Kind::Targeted) {
        for (int i = 0; i < 16; ++i, now += 11) e.Observe(o, now, &started);
    } else {
        o.value = cues::BloodStrength(40.0f, 200.0f, 0.45f);  // a heavy hit at 45 % health
        o.edge = true;
        e.Observe(o, now, &started);
        now += 180;
    }
    cues::Lobe lobes[16];
    const int n = e.Lobes(now, s, lobes, 16);
    return cues::Apply(comfort::ShapeFor(comfort::Strength::Off, 0.0f, 0.0f), cues::Resolve(lobes, n), 0.0f, s);
}

int WritePreviews(const std::string& dir) {
    constexpr UINT kSize = 480;
    const float t = std::tan(50.0f * cues::kDeg);  // a 100 degree eye, about a headset's
    const vignette::Frustum view{-t, t, t, -t};
    struct Case {
        Kind kind;
        const char* name;
        const char* side;
        float x, z;
    };
    const Case cases[] = {
        {Kind::Seen, "SEEN", "LEFT", -600.0f, 300.0f},       {Kind::Seen, "SEEN", "RIGHT", 600.0f, 300.0f},
        {Kind::Seen, "SEEN", "BEHIND", 0.0f, -600.0f},       {Kind::Targeted, "TARGETED", "LEFT", -300.0f, 150.0f},
        {Kind::Targeted, "TARGETED", "RIGHT", 300.0f, 150.0f}, {Kind::Targeted, "TARGETED", "BEHIND", 0.0f, -300.0f},
        {Kind::Hit, "HIT", "LEFT", -300.0f, 150.0f},         {Kind::Hit, "HIT", "RIGHT", 300.0f, 150.0f},
        {Kind::Hit, "HIT", "BEHIND", 0.0f, -300.0f},
    };
    constexpr UINT kGap = 8;
    Picture sheet;
    sheet.w = sheet.h = kSize * 3 + kGap * 4;
    sheet.rgb.assign(static_cast<size_t>(sheet.w) * sheet.h * 3, 0.08f);
    int written = 0;
    for (int i = 0; i < 9; ++i) {
        const Case& c = cases[i];
        const comfort::Shape shape = Moment(c.kind, c.x, c.z);
        const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f}, white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        std::vector<uint8_t> onBlack, onWhite;
        if (!Render(view, shape, kSize, kSize, black, false, &onBlack) ||
            !Render(view, shape, kSize, kSize, white, false, &onWhite)) {
            std::printf("FAIL previews: could not draw %s %s\n", c.name, c.side);
            return 1;
        }
        // The shader's colour and alpha from the two: on black c*a, on white c*a + 1 - a.
        Picture p = Scene(kSize);
        for (UINT y = 0; y < kSize; ++y) {
            for (UINT x = 0; x < kSize; ++x) {
                const size_t k = (static_cast<size_t>(y) * kSize + x) * 4;
                float a = 0.0f;
                for (int ch = 0; ch < 3; ++ch) a += 1.0f - (onWhite[k + ch] - onBlack[k + ch]) / 255.0f;
                a = std::fmin(std::fmax(a / 3.0f, 0.0f), 1.0f);
                float* px = p.At(x, y);
                for (int ch = 0; ch < 3; ++ch) px[ch] = px[ch] * (1.0f - a) + onBlack[k + ch] / 255.0f;
                // The 30 degree edge of the clear middle, dotted.
                float tx = 0.0f, ty = 0.0f;
                PixelTangents(view, x, y, kSize, kSize, &tx, &ty);
                const float deg = std::atan(std::sqrt(tx * tx + ty * ty)) / cues::kDeg;
                const float around = std::atan2(ty, tx) / cues::kDeg + 180.0f;
                if (std::fabs(deg - cues::kInner) < 0.18f && static_cast<int>(around / 4.0f) % 2 == 0) {
                    for (int ch = 0; ch < 3; ++ch) px[ch] = px[ch] * 0.5f + 0.5f;
                }
            }
        }
        std::string label = std::string(c.name) + " - " + c.side;
        Label(p, 14, 14, label.c_str(), 3);
        std::string file = std::string(c.name) + "_" + c.side;
        for (char& ch : file) ch = static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
        const std::string path = dir + "/" + file + ".png";
        if (!SavePng(p, path)) {
            std::printf("FAIL previews: could not write %s\n", path.c_str());
            return 1;
        }
        ++written;
        const UINT ox = kGap + (i % 3) * (kSize + kGap), oy = kGap + (i / 3) * (kSize + kGap);
        for (UINT y = 0; y < kSize; ++y) {
            std::memcpy(sheet.At(ox, oy + y), p.At(0, y), sizeof(float) * 3 * kSize);
        }
    }
    const std::string sheetPath = dir + "/all_cues.png";
    if (!SavePng(sheet, sheetPath)) {
        std::printf("FAIL previews: could not write %s\n", sheetPath.c_str());
        return 1;
    }
    std::printf("previews: %d cues and the sheet written to %s\n", written, dir.c_str());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    TestSettings();
    TestWays();
    TestAmounts();
    TestHits();
    TestEngine();
    TestResolve();
    TestShape();
    TestDraw();
    std::printf("peripheral cues: %d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0 && argc >= 3 && std::strcmp(argv[1], "--write-previews") == 0) {
        return WritePreviews(argv[2]);
    }
    return g_failures == 0 ? 0 : 1;
}
