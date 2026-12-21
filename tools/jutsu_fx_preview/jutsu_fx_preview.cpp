// The jutsu effects' preview tool (docs/JUTSU-FX.md): the mod's own jutsu looks (Ikazuchi's
// lightning and the Iai Flash's steel: render/Bolt.cpp; the fire of Chi-Homura, Onibi and the Spirit
// school: render/Flame.cpp; Gofu's talismans: render/Paper.cpp; a block's sparks: render/Sparks.cpp)
// drawn by the very painters and shaders the headset uses, over a small made-up scene with a depth
// buffer the way the game's is (reverse-Z, render/GameDepth.h): dusk ground, two enemies, a rock and
// the player's forearm in front. One PNG an effect and an eye, to judge a look without the headset.
//
//   jutsu_fx_preview <output folder> [--prefix before-] [--only name] [--hw] [--bench N]
//                    [--size 640] [--both]
//
// --hw: the graphics card instead of the software device. --bench N (with --hw): draws each effect
// N times at one eye's size in the headset (2150x2304) and prints the card's time for its draws.
// --both: both eyes side by side (the stereo pair), else the left eye only.
//
// Not a test: nothing is checked. Built with the mod (CMakeLists.txt), run by hand.

#include <windows.h>

#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "game/Onibi.h"
#include "render/Bolt.h"
#include "render/Flame.h"
#include "render/GameDepth.h"
#include "render/Paper.h"
#include "render/PngWrite.h"
#include "render/Sparks.h"

using namespace tsv;

namespace {

constexpr float kTan = 1.0f;          // the image's half-angle tangents (about 90 degrees across)
constexpr float kEyeHeight = 165.0f;  // cm
constexpr float kHalfIpd = 3.2f;      // cm
constexpr float kPitchDeg = -9.0f;

struct V3 {
    float x, y, z;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Norm(V3 a) {
    const float l = std::sqrt(Dot(a, a));
    return l > 0.0f ? a * (1.0f / l) : a;
}

// The camera as SparkMath.h's ToImage wants it: rows forward, left, up, then the position.
struct Camera {
    V3 forward, left, up, at;
    void Fill(float m[16]) const {
        std::memset(m, 0, 16 * sizeof(float));
        m[0] = forward.x, m[1] = forward.y, m[2] = forward.z;
        m[4] = left.x, m[5] = left.y, m[6] = left.z;
        m[8] = up.x, m[9] = up.y, m[10] = up.z;
        m[12] = at.x, m[13] = at.y, m[14] = at.z, m[15] = 1.0f;
    }
};

Camera EyeCamera(int eye) {
    const float p = kPitchDeg * 3.14159265f / 180.0f;
    Camera c;
    c.forward = {std::cos(p), 0.0f, std::sin(p)};
    c.left = {0.0f, 1.0f, 0.0f};
    c.up = {-std::sin(p), 0.0f, std::cos(p)};
    c.at = V3{0.0f, 0.0f, kEyeHeight} + c.left * (eye == 0 ? kHalfIpd : -kHalfIpd);
    return c;
}

// --- The made-up scene: dusk, ground, two enemies, a rock, the player's forearm ------------------

struct Hit {
    float t = 1e30f;
    V3 n{0, 0, 1};
    V3 albedo{0, 0, 0};
};

void Plane(V3 o, V3 d, Hit* h) {
    if (d.z >= -1e-6f) return;
    const float t = -o.z / d.z;
    if (t > 0.0f && t < h->t) {
        const V3 p = o + d * t;
        const bool check = (static_cast<int>(std::floor(p.x / 60.0f)) + static_cast<int>(std::floor(p.y / 60.0f))) & 1;
        h->t = t;
        h->n = {0, 0, 1};
        h->albedo = check ? V3{0.20f, 0.23f, 0.10f} : V3{0.16f, 0.18f, 0.08f};
    }
}

void Sphere(V3 o, V3 d, V3 c, float r, V3 albedo, Hit* h) {
    const V3 oc = o - c;
    const float b = Dot(oc, d), cc = Dot(oc, oc) - r * r, a = Dot(d, d);
    const float disc = b * b - a * cc;
    if (disc < 0.0f) return;
    const float t = (-b - std::sqrt(disc)) / a;
    if (t > 0.0f && t < h->t) {
        h->t = t;
        h->n = Norm(o + d * t - c);
        h->albedo = albedo;
    }
}

// Upright cylinder at (cx, cy) from z0 to z1.
void Cylinder(V3 o, V3 d, float cx, float cy, float r, float z0, float z1, V3 albedo, Hit* h) {
    const float ox = o.x - cx, oy = o.y - cy;
    const float a = d.x * d.x + d.y * d.y, b = ox * d.x + oy * d.y, c = ox * ox + oy * oy - r * r;
    const float disc = b * b - a * c;
    if (a < 1e-9f || disc < 0.0f) return;
    const float t = (-b - std::sqrt(disc)) / a;
    const float z = o.z + d.z * t;
    if (t > 0.0f && t < h->t && z >= z0 && z <= z1) {
        h->t = t;
        const V3 p = o + d * t;
        h->n = Norm(V3{p.x - cx, p.y - cy, 0.0f});
        h->albedo = albedo;
    }
}

void Box(V3 o, V3 d, V3 lo, V3 hi, V3 albedo, Hit* h) {
    float tmin = -1e30f, tmax = 1e30f;
    int axis = 0;
    float sign = 1.0f;
    const float oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z}, l[3] = {lo.x, lo.y, lo.z}, u[3] = {hi.x, hi.y, hi.z};
    for (int k = 0; k < 3; ++k) {
        if (std::fabs(dd[k]) < 1e-9f) {
            if (oo[k] < l[k] || oo[k] > u[k]) return;
            continue;
        }
        float t0 = (l[k] - oo[k]) / dd[k], t1 = (u[k] - oo[k]) / dd[k];
        float s = -1.0f;
        if (t0 > t1) std::swap(t0, t1), s = 1.0f;
        if (t0 > tmin) tmin = t0, axis = k, sign = s;
        tmax = std::min(tmax, t1);
    }
    if (tmin > tmax || tmin <= 0.0f || tmin >= h->t) return;
    h->t = tmin;
    h->n = {axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f};
    h->albedo = albedo;
}

void Capsule(V3 o, V3 d, V3 a, V3 b, float r, V3 albedo, Hit* h) {
    // Marched: it is small and near.
    float t = 0.0f;
    for (int i = 0; i < 64 && t < 200.0f; ++i) {
        const V3 p = o + d * t;
        const V3 ab = b - a;
        const float s = std::clamp(Dot(p - a, ab) / Dot(ab, ab), 0.0f, 1.0f);
        const V3 q = p - (a + ab * s);
        const float dist = std::sqrt(Dot(q, q)) - r;
        if (dist < 0.05f) {
            if (t < h->t) {
                h->t = t;
                h->n = Norm(q);
                h->albedo = albedo;
            }
            return;
        }
        t += dist;
    }
}

constexpr V3 kForearmFrom{22.0f, -24.0f, 124.0f}, kForearmTo{52.0f, -15.0f, 136.0f};
constexpr V3 kHand{56.0f, -14.0f, 138.0f};

Hit Trace(V3 o, V3 d) {
    Hit h;
    Plane(o, d, &h);
    const V3 cloth{0.26f, 0.13f, 0.09f}, skin{0.45f, 0.34f, 0.27f}, stone{0.30f, 0.30f, 0.32f};
    Cylinder(o, d, 320.0f, -40.0f, 24.0f, 0.0f, 150.0f, cloth, &h);
    Sphere(o, d, {320.0f, -40.0f, 166.0f}, 13.0f, skin, &h);
    Cylinder(o, d, 430.0f, 120.0f, 24.0f, 0.0f, 150.0f, cloth, &h);
    Sphere(o, d, {430.0f, 120.0f, 166.0f}, 13.0f, skin, &h);
    Box(o, d, {520.0f, -280.0f, 0.0f}, {640.0f, -130.0f, 140.0f}, stone, &h);
    Capsule(o, d, kForearmFrom, kForearmTo, 5.5f, V3{0.32f, 0.22f, 0.16f}, &h);
    Sphere(o, d, kHand, 5.0f, skin, &h);
    return h;
}

uint8_t ToSrgb(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    const float s = v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
    return static_cast<uint8_t>(std::lround(s * 255.0f));
}

// The scene for one eye: sRGB bytes and the game's depth (R32_FLOAT, reverse-Z, sky 0).
void MakeScene(int eye, int w, int h, std::vector<uint8_t>* rgba, std::vector<float>* depth) {
    const Camera c = EyeCamera(eye);
    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    const V3 sun = Norm(V3{-0.5f, 0.55f, 0.35f});
    rgba->assign(static_cast<size_t>(w) * h * 4, 255);
    depth->assign(static_cast<size_t>(w) * h, 0.0f);
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            const float x = ((px + 0.5f) / w * 2.0f - 1.0f) * aspect;
            const float y = 1.0f - (py + 0.5f) / h * 2.0f;
            const V3 d = c.forward + c.left * (-x * kTan) + c.up * (y * kTan);
            const Hit hit = Trace(c.at, d);
            V3 col;
            float dev = 0.0f;
            if (hit.t < 1e29f) {
                const float lit = std::max(0.0f, Dot(hit.n, sun));
                const V3 amb{0.20f, 0.23f, 0.33f}, sunCol{0.95f, 0.62f, 0.40f};
                col = V3{hit.albedo.x * (amb.x + sunCol.x * lit), hit.albedo.y * (amb.y + sunCol.y * lit),
                         hit.albedo.z * (amb.z + sunCol.z * lit)};
                dev = gamedepth::DeviceDepth(hit.t);  // the ray's forward part is 1: t is the depth
            } else {
                const float u = std::clamp(Dot(Norm(d), V3{0, 0, 1}), 0.0f, 1.0f);
                col = V3{0.28f, 0.22f, 0.26f} * (1.0f - u) + V3{0.04f, 0.06f, 0.14f} * u;
            }
            uint8_t* p = &(*rgba)[(static_cast<size_t>(py) * w + px) * 4];
            p[0] = ToSrgb(col.x), p[1] = ToSrgb(col.y), p[2] = ToSrgb(col.z), p[3] = 255;
            (*depth)[static_cast<size_t>(py) * w + px] = dev;
        }
    }
}

// --- The effects -----------------------------------------------------------------------------

constexpr float kTime = 3.37f;  // s, the shaders' clock

struct Effect {
    const char* name;
    bolt::Scene bolt;
    flame::Scene fire[3];
    int fires = 0;
    paper::Scene paper;
    sparks::Burst burst;
    float burstAge = -1.0f;
};

V3 At(const float p[3]) { return {p[0], p[1], p[2]}; }
void Put(V3 v, float out[3]) { out[0] = v.x, out[1] = v.y, out[2] = v.z; }

std::vector<Effect> MakeEffects(const uint8_t*) {
    std::vector<Effect> all;
    {
        Effect e{"ikazuchi"};
        bolt::Bolt b[3];
        b[0].kind = bolt::Kind::Main;
        Put({250.0f, -70.0f, 1100.0f}, b[0].from);
        Put({320.0f, -40.0f, 115.0f}, b[0].to);
        b[0].age = 0.03f, b[0].seed = 11;
        b[1].kind = bolt::Kind::Jump;
        Put({320.0f, -40.0f, 115.0f}, b[1].from);
        Put({430.0f, 120.0f, 115.0f}, b[1].to);
        b[1].age = 0.03f, b[1].seed = 23;
        b[2].kind = bolt::Kind::Fork;
        Put({320.0f, -40.0f, 115.0f}, b[2].from);
        Put({250.0f, -120.0f, 0.0f}, b[2].to);
        b[2].age = 0.03f, b[2].seed = 37;
        bolt::Build(b, 3, 5, &e.bolt);
        all.push_back(e);
    }
    {
        Effect e{"ikazuchi_aim"};
        bolt::Bolt b;
        b.kind = bolt::Kind::Aim;
        Put(kHand, b.from);
        Put({430.0f, 120.0f, 115.0f}, b.to);
        b.age = 0.6f, b.seed = 5;
        bolt::Build(&b, 1, 9, &e.bolt);
        all.push_back(e);
    }
    {
        // The Iai Flash's steel (game/IaiFx.h, colour 2): the tip's trail of a cut across the front.
        Effect e{"iai_steel"};
        const int n = 10;
        for (int i = 0; i < n; ++i) {
            const float a0 = -0.9f + 1.8f * i / n, a1 = -0.9f + 1.8f * (i + 1) / n;
            const V3 p0{95.0f + 25.0f * std::cos(a0), 60.0f * std::sin(a0), 150.0f - 30.0f * a0};
            const V3 p1{95.0f + 25.0f * std::cos(a1), 60.0f * std::sin(a1), 150.0f - 30.0f * a1};
            Put(p0, e.bolt.seg[i][0]);
            Put(p1, e.bolt.seg[i][1]);
            const float life = 0.35f + 0.65f * static_cast<float>(i + 1) / n;
            e.bolt.look[i][0] = 1.1f, e.bolt.look[i][1] = life, e.bolt.look[i][2] = 2.0f, e.bolt.look[i][3] = 0.5f;
            e.bolt.key[i] = 100u + i;
        }
        e.bolt.count = n;
        all.push_back(e);
    }
    {
        // Chi-Homura: the black-red fire along the drawn blade in the right hand.
        Effect e{"chi_homura"};
        flame::Scene& s = e.fire[0];
        const float guard[3] = {kHand.x + 4.0f, kHand.y + 1.0f, kHand.z + 2.0f};
        const float tip[3] = {150.0f, -2.0f, 152.0f};
        s.count = flame::BladeTongues(guard, tip, flame::kBladeDefault, 1.0f, s.tongue);
        s.strength = 1.0f;
        const flame::Ramp& r = flame::kRamps[flame::kRampDefault];
        std::memcpy(s.color, r.color, sizeof(s.color));
        s.dark = r.dark, s.rim = r.rim;
        s.core = true;
        std::memcpy(s.coreFrom, guard, sizeof(guard));
        std::memcpy(s.coreTo, tip, sizeof(tip));
        s.coreRadius = flame::kCoreRadius;
        e.fires = 1;
        all.push_back(e);
    }
    {
        // Chi-Homura in crimson, the aura round an enemy's feet (as round the player's own).
        Effect e{"fire_crimson"};
        flame::Scene& s = e.fire[0];
        const float feet[3] = {320.0f, -40.0f, 0.0f};
        s.count = flame::AuraTongues(feet, 6, 1.0f, 0.4f, s.tongue);
        s.strength = 1.0f;
        std::memcpy(s.color, flame::kRamps[flame::kRampCrimson].color, sizeof(s.color));
        e.fires = 1;
        all.push_back(e);
    }
    {
        // Fire on open ground, nearer and bigger: the pool of its light on the ground round it.
        Effect e{"fire_ground"};
        flame::Scene& s = e.fire[0];
        const float feet[3] = {230.0f, 40.0f, 0.0f};
        s.count = flame::AuraTongues(feet, 6, 1.5f, 1.1f, s.tongue);
        s.strength = 1.0f;
        std::memcpy(s.color, flame::kRamps[flame::kRampCrimson].color, sizeof(s.color));
        e.fires = 1;
        all.push_back(e);
    }
    {
        // Onibi: the ghost fire's ball in flight, and a burst at the first enemy's feet.
        Effect e{"onibi"};
        flame::Scene& s = e.fire[0];
        const float ball[3] = {170.0f, -25.0f, 128.0f};
        int n = onibi::BallTongues(ball, 1.0f, 1.0f, kTime, s.tongue);
        const float at[3] = {320.0f, -40.0f, 0.0f};
        n += onibi::BurstTongues(at, 0.22f, 1.0f, s.tongue + n);
        s.count = std::min(n, flame::kTongues);
        s.core = true;
        std::memcpy(s.coreFrom, ball, sizeof(ball));
        std::memcpy(s.coreTo, ball, sizeof(ball));
        s.coreFrom[2] -= 1.5f, s.coreTo[2] += 1.5f;
        s.coreRadius = onibi::kBallCore;
        s.strength = 1.0f;
        std::memcpy(s.color, onibi::kRamp, sizeof(s.color));
        e.fires = 1;
        all.push_back(e);
    }
    {
        // Hitodama: soul flames round the player (the Spirit school's ramp), one behind the enemy.
        Effect e{"hitodama"};
        flame::Scene& s = e.fire[0];
        const float places[7][3] = {{120, 55, 150}, {140, -70, 120}, {160, 20, 175}, {105, -25, 105},
                                    {190, 80, 110}, {300, -60, 150}, {340, -30, 120}};
        for (int i = 0; i < 7; ++i) {
            flame::Tongue& g = s.tongue[i];
            std::memcpy(g.at, places[i], sizeof(g.at));
            g.height = 7.0f * 1.3f, g.radius = 3.5f * 1.3f;
            g.at[2] -= g.height * 0.5f;
            g.bright = 1.0f, g.ember = 0.8f;
            g.seed = std::fmod(0.21f + 0.618034f * i, 1.0f);
        }
        s.count = 7;
        s.strength = 1.0f;
        std::memcpy(s.color, flame::kRamps[flame::RampIndex("spirit")].color, sizeof(s.color));
        e.fires = 1;
        all.push_back(e);
    }
    {
        // Hitodama's soul flames close round the player's hand, one behind the forearm.
        Effect e{"hitodama_close"};
        flame::Scene& s = e.fire[0];
        const float places[4][3] = {{70, 12, 150}, {85, -40, 128}, {40, -16, 116}, {95, 25, 132}};
        for (int i = 0; i < 4; ++i) {
            flame::Tongue& g = s.tongue[i];
            std::memcpy(g.at, places[i], sizeof(g.at));
            g.height = 7.0f * 1.3f, g.radius = 3.5f * 1.3f;
            g.at[2] -= g.height * 0.5f;
            g.bright = 1.0f, g.ember = 0.8f;
            g.seed = std::fmod(0.43f + 0.618034f * i, 1.0f);
        }
        s.count = 4;
        s.strength = 1.0f;
        std::memcpy(s.color, flame::kRamps[flame::RampIndex("spirit")].color, sizeof(s.color));
        e.fires = 1;
        all.push_back(e);
    }
    {
        // Gofu: three talismans in front, one half burned.
        Effect e{"gofu"};
        paper::Scene& p = e.paper;
        const float places[3][3] = {{62, 22, 150}, {70, -8, 162}, {58, -30, 140}};
        for (int i = 0; i < 3; ++i) {
            paper::Sheet& sh = p.sheet[i];
            std::memcpy(sh.center, places[i], sizeof(sh.center));
            const float face[3] = {-1.0f, -places[i][1] * 0.01f, 0.1f};
            paper::Frame(face, &sh);
            sh.seed = 0.2f + 0.3f * i;
            sh.burn = i == 2 ? 0.45f : 0.0f;
            sh.bend = 1.2f;
        }
        p.count = 3;
        all.push_back(e);
    }
    {
        Effect e{"sparks"};
        e.burst.power = 1.0f;
        Put({292.0f, -32.0f, 128.0f}, e.burst.at);  // on the enemy's front: its flash lights him
        Put({-0.3f, 0.2f, 1.0f}, e.burst.away);
        e.burst.seed = 77;
        e.burstAge = 0.06f;
        all.push_back(e);
    }
    return all;
}

// --- D3D12 -------------------------------------------------------------------------------------

struct Rig {
    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    ID3D12Fence* fence = nullptr;
    uint64_t value = 0;
};
Rig g_rig;

bool Start(bool hardware) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
    if (hardware) {
        IDXGIAdapter1* a1 = nullptr;
        if (FAILED(factory->EnumAdapters1(0, &a1))) return false;
        adapter = a1;
    } else if (FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)))) {
        return false;
    }
    return SUCCEEDED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g_rig.device))) &&
           SUCCEEDED(g_rig.device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&g_rig.queue))) &&
           SUCCEEDED(g_rig.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_rig.fence)));
}

void Wait() {
    g_rig.queue->Signal(g_rig.fence, ++g_rig.value);
    g_rig.fence->SetEventOnCompletion(g_rig.value, nullptr);
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = from;
    b.Transition.StateAfter = to;
    return b;
}

ID3D12Resource* Texture(DXGI_FORMAT format, int w, int h, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = static_cast<UINT64>(w);
    d.Height = static_cast<UINT>(h);
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.Format = format;
    d.SampleDesc = {1, 0};
    d.Flags = flags;
    ID3D12Resource* r = nullptr;
    g_rig.device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&r));
    return r;
}

ID3D12Resource* Buffer(D3D12_HEAP_TYPE type, UINT64 size, D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES heap{type};
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = size;
    d.Height = 1;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.SampleDesc = {1, 0};
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* r = nullptr;
    g_rig.device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&r));
    return r;
}

UINT Pitch(int w, int bytes) { return (static_cast<UINT>(w) * bytes + 255u) & ~255u; }

struct Painters {
    bolt::Painter bolt;
    flame::Painter flame;
    paper::Painter paper;
    sparks::Painter sparks;
};

// One eye: the scene, then the effect over it. Returns the image (RGBA bytes) and the time of the
// effect's draws (ms, with `bench`).
bool RenderEye(Painters& painters, const Effect& e, int eye, int w, int h, int bench, std::vector<uint8_t>* out,
               double* ms) {
    ID3D12Device* device = g_rig.device;
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    std::vector<uint8_t> scene;
    std::vector<float> depth;
    MakeScene(eye, w, h, &scene, &depth);

    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator));
    device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr, IID_PPV_ARGS(&list));
    device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvHeap));
    ID3D12Resource* target = Texture(format, w, h, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12Resource* depthTex = Texture(DXGI_FORMAT_R32_FLOAT, w, h, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
    const UINT colourPitch = Pitch(w, 4), depthPitch = Pitch(w, 4);
    ID3D12Resource* upload = Buffer(D3D12_HEAP_TYPE_UPLOAD, static_cast<UINT64>(colourPitch) * h * 2, D3D12_RESOURCE_STATE_GENERIC_READ);
    ID3D12Resource* readback = Buffer(D3D12_HEAP_TYPE_READBACK, static_cast<UINT64>(colourPitch) * h, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12QueryHeap* queries = nullptr;
    ID3D12Resource* times = nullptr;
    if (bench > 0) {
        D3D12_QUERY_HEAP_DESC q{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, 2, 0};
        device->CreateQueryHeap(&q, IID_PPV_ARGS(&queries));
        times = Buffer(D3D12_HEAP_TYPE_READBACK, 16, D3D12_RESOURCE_STATE_COPY_DEST);
    }
    if (!allocator || !list || !rtvHeap || !target || !depthTex || !upload || !readback) {
        std::printf("jutsu_fx_preview: could not set up the device's resources\n");
        return false;
    }
    uint8_t* mapped = nullptr;
    upload->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
    for (int y = 0; y < h; ++y) {
        std::memcpy(mapped + static_cast<size_t>(y) * colourPitch, &scene[static_cast<size_t>(y) * w * 4], static_cast<size_t>(w) * 4);
        std::memcpy(mapped + static_cast<size_t>(colourPitch) * h + static_cast<size_t>(y) * depthPitch,
                    &depth[static_cast<size_t>(y) * w], static_cast<size_t>(w) * 4);
    }
    upload->Unmap(0, nullptr);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.pResource = upload;
    to.pResource = target;
    from.PlacedFootprint = {0, {format, static_cast<UINT>(w), static_cast<UINT>(h), 1, colourPitch}};
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    to.pResource = depthTex;
    from.PlacedFootprint = {static_cast<UINT64>(colourPitch) * h, {DXGI_FORMAT_R32_FLOAT, static_cast<UINT>(w), static_cast<UINT>(h), 1, depthPitch}};
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    const D3D12_RESOURCE_BARRIER ready[2] = {
        Transition(target, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET),
        Transition(depthTex, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)};
    list->ResourceBarrier(2, ready);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    const D3D12_VIEWPORT viewport{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
    const D3D12_RECT scissor{0, 0, w, h};

    // This eye's view of the effect.
    float camera[16];
    EyeCamera(eye).Fill(camera);
    const float tanV = kTan, tanH = kTan * static_cast<float>(w) / static_cast<float>(h);
    bolt::Shown boltShown;
    bolt::Project(e.bolt, camera, tanH, tanV, &boltShown);
    flame::Shown fireShown[3];
    for (int i = 0; i < e.fires; ++i) flame::Project(e.fire[i], kTime, camera, tanH, tanV, &fireShown[i]);
    paper::Shown paperShown;
    paper::Project(e.paper, kTime, camera, tanH, tanV, &paperShown);
    sparks::Shown sparkShown;
    if (e.burstAge >= 0.0f) sparks::Project(e.burst, e.burstAge, camera, tanH, tanV, &sparkShown);
    paper::DepthInput paperDepth;
    paperDepth.texture = depthTex;
    const gamedepth::Params gp = gamedepth::MakeParams(true);
    paperDepth.params[0] = gp.x, paperDepth.params[1] = gp.y, paperDepth.params[2] = gp.z, paperDepth.params[3] = gp.w;
    fxdepth::Input fx;
    fx.texture = depthTex;
    fx.params[0] = gp.x, fx.params[1] = gp.y, fx.params[2] = gp.z, fx.params[3] = gp.w;

    const auto draw = [&]() {
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &scissor);
        list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        if (paperShown.strength > 0.0f) painters.paper.Draw(list, paperShown, w, h, &paperDepth);
        if (sparkShown.strength > 0.0f) painters.sparks.Draw(list, sparkShown, w, h, &fx);
        for (int i = 0; i < e.fires; ++i) painters.flame.Draw(list, fireShown[i], w, h, &fx);
        if (boltShown.strength > 0.0f) painters.bolt.Draw(list, boltShown, w, h, &fx);
    };
    if (bench > 0) {
        list->EndQuery(queries, D3D12_QUERY_TYPE_TIMESTAMP, 0);
        for (int i = 0; i < bench; ++i) draw();
        list->EndQuery(queries, D3D12_QUERY_TYPE_TIMESTAMP, 1);
        list->ResolveQueryData(queries, D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, times, 0);
    } else {
        draw();
    }
    const D3D12_RESOURCE_BARRIER copyOut = Transition(target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    list->ResourceBarrier(1, &copyOut);
    D3D12_TEXTURE_COPY_LOCATION back{}, src{};
    back.pResource = readback;
    back.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    back.PlacedFootprint = {0, {format, static_cast<UINT>(w), static_cast<UINT>(h), 1, colourPitch}};
    src.pResource = target;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&back, 0, 0, 0, &src, nullptr);
    list->Close();
    ID3D12CommandList* lists[] = {list};
    g_rig.queue->ExecuteCommandLists(1, lists);
    Wait();
    if (FAILED(device->GetDeviceRemovedReason())) {
        std::printf("jutsu_fx_preview: the device was removed\n");
        return false;
    }
    uint8_t* data = nullptr;
    readback->Map(0, nullptr, reinterpret_cast<void**>(&data));
    out->resize(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        std::memcpy(&(*out)[static_cast<size_t>(y) * w * 4], data + static_cast<size_t>(y) * colourPitch, static_cast<size_t>(w) * 4);
    }
    readback->Unmap(0, nullptr);
    *ms = 0.0;
    if (bench > 0) {
        uint64_t* t = nullptr;
        times->Map(0, nullptr, reinterpret_cast<void**>(&t));
        uint64_t frequency = 1;
        g_rig.queue->GetTimestampFrequency(&frequency);
        *ms = static_cast<double>(t[1] - t[0]) * 1000.0 / static_cast<double>(frequency) / bench;
        times->Unmap(0, nullptr);
        times->Release();
        queries->Release();
    }
    for (IUnknown* u : std::initializer_list<IUnknown*>{list, allocator, rtvHeap, target, depthTex, upload, readback}) u->Release();
    return true;
}

// The letter for the talismans, as paper_selftest draws it (the system's fonts; none: no letter).
bool Letter(uint8_t* mark) {
    HDC dc = CreateCompatibleDC(nullptr);
    bool ok = false;
    for (const wchar_t* name : {L"Yu Mincho", L"Yu Gothic", L"Meiryo", L"MS Gothic"}) {
        HFONT font = CreateFontW(-120, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, name);
        HGDIOBJ old = SelectObject(dc, font);
        wchar_t wc = 0x8B77;
        WORD index = 0xFFFF;
        MAT2 m = {};
        m.eM11.value = m.eM22.value = 1;
        GLYPHMETRICS gm = {};
        if (GetGlyphIndicesW(dc, &wc, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR && index != 0xFFFF) {
            const DWORD size = GetGlyphOutlineW(dc, wc, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &m);
            if (size != GDI_ERROR && size > 0) {
                std::vector<uint8_t> grey(size), alpha;
                GetGlyphOutlineW(dc, wc, GGO_GRAY8_BITMAP, &gm, size, grey.data(), &m);
                const int w = static_cast<int>(gm.gmBlackBoxX), h = static_cast<int>(gm.gmBlackBoxY), pitch = (w + 3) & ~3;
                alpha.resize(static_cast<size_t>(w) * h);
                for (int y = 0; y < h; ++y) {
                    for (int x = 0; x < w; ++x) alpha[y * w + x] = static_cast<uint8_t>(std::min(255, grey[y * pitch + x] * 4));
                }
                ok = paper::FitMark(alpha.data(), w, h, mark);
            }
        }
        SelectObject(dc, old);
        DeleteObject(font);
        if (ok) break;
    }
    DeleteDC(dc);
    return ok;
}

bool WritePng(const std::string& path, const std::vector<uint8_t>& rgba, int w, int h) {
    const std::vector<uint8_t> png = png::Encode(rgba.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h), static_cast<size_t>(w) * 4);
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
    std::fclose(f);
    return ok;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("jutsu_fx_preview <output folder> [--prefix p] [--only name] [--hw] [--bench N] [--size px] [--both]\n");
        return 2;
    }
    std::string folder = argv[1], prefix, only;
    bool hardware = false, both = false;
    int bench = 0, size = 640;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--prefix" && i + 1 < argc) prefix = argv[++i];
        else if (a == "--only" && i + 1 < argc) only = argv[++i];
        else if (a == "--hw") hardware = true;
        else if (a == "--both") both = true;
        else if (a == "--bench" && i + 1 < argc) bench = std::atoi(argv[++i]);
        else if (a == "--size" && i + 1 < argc) size = std::atoi(argv[++i]);
    }
    if (bench > 0 && !hardware) {
        std::printf("jutsu_fx_preview: --bench times the graphics card: add --hw\n");
        return 2;
    }
    if (!Start(hardware)) {
        std::printf("jutsu_fx_preview: no %s device\n", hardware ? "hardware" : "software");
        return 1;
    }
    static uint8_t mark[paper::kMark * paper::kMark];
    const bool marked = Letter(mark);
    Painters painters;
    bolt::Error be;
    flame::Error fe;
    paper::Error pe;
    sparks::Error se;
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    if (!painters.bolt.Initialize(g_rig.device, format, &be) || !painters.flame.Initialize(g_rig.device, format, &fe) ||
        !painters.paper.Initialize(g_rig.device, format, marked ? mark : nullptr, &pe) ||
        !painters.sparks.Initialize(g_rig.device, format, &se)) {
        std::printf("jutsu_fx_preview: a painter failed: bolt %s, flame %s, paper %s, sparks %s\n", be.step, fe.step, pe.step, se.step);
        return 1;
    }
    const int w = bench > 0 ? 2150 : size, h = bench > 0 ? 2304 : size;
    for (const Effect& e : MakeEffects(marked ? mark : nullptr)) {
        if (!only.empty() && only != e.name) continue;
        std::vector<uint8_t> eyes[2];
        double ms[2] = {};
        const int count = both || bench > 0 ? 2 : 1;
        for (int eye = 0; eye < count; ++eye) {
            if (!RenderEye(painters, e, eye, w, h, bench, &eyes[eye], &ms[eye])) return 1;
        }
        if (bench > 0) {
            std::printf("jutsu_fx_preview: bench %-13s %.3f ms the left eye, %.3f ms the right, %.3f ms both (%dx%d, %d passes)\n",
                        e.name, ms[0], ms[1], ms[0] + ms[1], w, h, bench);
            continue;
        }
        std::vector<uint8_t> image;
        int iw = w;
        if (count == 2) {
            iw = w * 2;
            image.resize(static_cast<size_t>(iw) * h * 4);
            for (int y = 0; y < h; ++y) {
                for (int eye = 0; eye < 2; ++eye) {
                    std::memcpy(&image[(static_cast<size_t>(y) * iw + static_cast<size_t>(eye) * w) * 4],
                                &eyes[eye][static_cast<size_t>(y) * w * 4], static_cast<size_t>(w) * 4);
                }
            }
        } else {
            image = eyes[0];
        }
        for (size_t i = 3; i < image.size(); i += 4) image[i] = 255;
        const std::string path = folder + "/" + prefix + e.name + ".png";
        std::printf("jutsu_fx_preview: %s %s\n", WritePng(path, image, iw, h) ? "wrote" : "could NOT write", path.c_str());
    }
    painters.bolt.Stop();
    painters.flame.Stop();
    painters.paper.Stop();
    painters.sparks.Stop();
    return 0;
}
