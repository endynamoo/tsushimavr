// Offline checks for the sparks of a block: where they go (src/render/SparkMath.h), and
// that they really draw (src/render/Sparks.cpp, on Windows' software device).
//
//   build\bin\sparks_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "game/CameraMath.h"
#include "render/Sparks.h"

using namespace tsv;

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

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

// A camera at the origin that looks along +X, with +Y on its left and +Z up.
constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

sparks::Burst At(float x, float power, uint32_t seed) {
    sparks::Burst burst;
    burst.at[0] = x;
    burst.power = power;
    burst.seed = seed;
    return burst;
}

float Far(const sparks::Burst& burst, int spark, float age) {
    float p[3];
    sparks::Place(burst, spark, age, p);
    return std::sqrt((p[0] - burst.at[0]) * (p[0] - burst.at[0]) +
                     (p[1] - burst.at[1]) * (p[1] - burst.at[1]) +
                     (p[2] - burst.at[2]) * (p[2] - burst.at[2]));
}

void TestPlace() {
    int all = 0;
    for (uint32_t seed = 1; seed < 6; ++seed) {
        sparks::Burst burst = At(100.0f, 1.0f, seed), weak = At(100.0f, 0.4f, seed);
        burst.away[1] = weak.away[1] = -3.0f;  // any length
        float toward = 0.0f, mean = 0.0f, meanWeak = 0.0f, least = 1.0f, most = 0.0f;
        int right = 0;
        for (int i = 0; i < sparks::kSparks; ++i) {
            float p[3], again[3];
            sparks::Place(burst, i, 0.0f, p);
            Check("place: they start where the blades met",
                  p[0] == 100.0f && p[1] == 0.0f && p[2] == 0.0f);
            sparks::Place(burst, i, 0.1f, p);
            sparks::Place(burst, i, 0.1f, again);
            Check("place: the same each time", std::memcmp(p, again, sizeof(p)) == 0);
            toward += p[1];
            right += p[1] < 0.0f;
            mean += Far(burst, i, 0.1f);
            meanWeak += Far(weak, i, 0.1f);
            const float speed = Far(burst, i, 0.004f) / 0.004f;
            Check("place: 2.5 to 9 m/s at first", speed > 240.0f && speed < 910.0f);
            const float life = sparks::Life(burst, i);
            least = std::min(least, life);
            most = std::max(most, life);
            // Without the pull of the ground, it would be this much higher.
            float late[3], early[3];
            sparks::Place(burst, i, 0.5f, late);
            sparks::Place(burst, i, 0.02f, early);
            const float gone = (1.0f - std::exp(-2.0f)) / (1.0f - std::exp(-0.08f));
            const float up = (early[2] + 490.0f * 0.0004f) * gone;
            Check("place: they fall", std::fabs(up - late[2] - 490.0f * 0.25f) < 1.5f);
        }
        Check("place: most go the way they should",
              toward < 0.0f && right > sparks::kSparks / 2 && right < sparks::kSparks);
        all += right;
        Check("place: further with more power", mean > 1.2f * meanWeak);
        Check("place: they last 0.24 to 0.6 s, and not all the same",
              least >= 0.239f && most <= 0.601f && most - least > 0.15f);
    }
    // 74.9% of 2000 bursts: with 240 sparks, 2.8% is one standard deviation.
    Check("place: about 3 of 4 in all", all >= 5 * sparks::kSparks * 66 / 100 &&
                                            all <= 5 * sparks::kSparks * 84 / 100);
    const sparks::Burst one = At(0.0f, 1.0f, 1), other = At(0.0f, 1.0f, 2);
    int same = 0;
    float up = 0.0f;
    for (int i = 0; i < sparks::kSparks; ++i) {
        float a[3], b[3];
        sparks::Place(one, i, 0.1f, a);
        sparks::Place(other, i, 0.1f, b);
        same += std::fabs(a[0] - b[0]) + std::fabs(a[1] - b[1]) < 1.0f;
        up += a[2];
    }
    Check("place: each burst is different", same < 8);
    Check("place: up, with no way to go", up > 0.0f);
}

void TestProject() {
    sparks::Shown shown, far_;
    const sparks::Burst burst = At(100.0f, 1.0f, 7);
    Check("project: shown", sparks::Project(burst, 0.05f, kCamera, 1.2f, 1.0f, &shown) &&
                                shown.strength == 1.0f);
    Check("project: the flash is in the middle",
          shown.flash[0] == 0.0f && shown.flash[1] == 0.0f &&
              std::fabs(shown.flash[2] - sparks::kFlash / 100.0f) < 1e-4f &&
              std::fabs(shown.flash[3] - std::exp(-0.05f / 0.06f)) < 1e-4f);
    Check("project: the image's shape", std::fabs(shown.aspect - 1.2f) < 1e-5f);
    int seen = 0;
    for (int i = 0; i < sparks::kSparks; ++i) {
        float p[3];
        sparks::Place(burst, i, 0.05f, p);
        seen += shown.look[i][1] > 0.0f;
        Check("project: its head is where it is",
              std::fabs(shown.streak[i][2] + p[1] / p[0]) < 1e-4f &&
                  std::fabs(shown.streak[i][3] - p[2] / p[0]) < 1e-4f);
        sparks::Place(burst, i, 0.05f - sparks::kStreak, p);
        Check("project: and its tail is where it was",
              std::fabs(shown.streak[i][0] + p[1] / p[0]) < 1e-4f &&
                  std::fabs(shown.streak[i][1] - p[2] / p[0]) < 1e-4f);
    }
    Check("project: all of them", seen == sparks::kSparks);
    sparks::Project(At(200.0f, 1.0f, 7), 0.05f, kCamera, 1.2f, 1.0f, &far_);
    Check("project: smaller further away", std::fabs(far_.flash[2] - sparks::kFlash / 200.0f) < 1e-4f &&
                                               far_.look[3][0] < 0.7f * shown.look[3][0]);
    sparks::Project(At(100.0f, 0.5f, 7), 0.05f, kCamera, 1.2f, 1.0f, &far_);
    Check("project: weaker with less power",
          far_.flash[2] < shown.flash[2] && far_.look[3][1] < shown.look[3][1]);
    sparks::Shown young, older;
    sparks::Project(burst, 0.02f, kCamera, 1.2f, 1.0f, &young);
    sparks::Project(burst, 0.12f, kCamera, 1.2f, 1.0f, &older);
    int both = 0;
    bool dims = true;
    for (int i = 0; i < sparks::kSparks; ++i) {
        if (older.look[i][1] > 0.0f) {
            ++both;
            dims = dims && older.look[i][1] < 0.8f * young.look[i][1];
        }
    }
    Check("project: each spark gets weaker", dims && both > sparks::kSparks / 2);
    float last = 1.0f;
    int lit = sparks::kSparks;
    bool fades = true;
    for (float age = 0.0f; age < 0.6f; age += 0.01f) {
        sparks::Project(burst, age, kCamera, 1.2f, 1.0f, &shown);
        int now = 0;
        float all = 0.0f;
        for (const auto& look : shown.look) {
            now += look[1] > 0.0f;
            all += look[1] / sparks::kSparks;
        }
        fades = fades && now <= lit && all <= last + 1e-6f;
        fades = fades && (age < 0.2499f) == (shown.flash[3] > 0.0f);
        last = all;
        lit = now;
    }
    Check("project: they go out one by one, and the flash is short", fades && lit < 12);
    Check("project: over after 0.6 s",
          !sparks::Project(burst, 0.6f, kCamera, 1.2f, 1.0f, &shown) && shown.strength == 0.0f);
    Check("project: not before it starts",
          !sparks::Project(burst, -0.01f, kCamera, 1.2f, 1.0f, &shown) &&
              !sparks::Project(burst, kNan, kCamera, 1.2f, 1.0f, &shown));
    Check("project: off, and a wrong power",
          !sparks::Project(At(100.0f, 0.0f, 7), 0.05f, kCamera, 1.2f, 1.0f, &shown) &&
              !sparks::Project(At(100.0f, 2.0f, 7), 0.05f, kCamera, 1.2f, 1.0f, &shown) &&
              !sparks::Project(At(100.0f, kNan, 7), 0.05f, kCamera, 1.2f, 1.0f, &shown));
    Check("project: nothing behind the eye, or at an unreadable place",
          !sparks::Project(At(-300.0f, 1.0f, 7), 0.05f, kCamera, 1.2f, 1.0f, &shown) &&
              !sparks::Project(At(kNan, 1.0f, 7), 0.05f, kCamera, 1.2f, 1.0f, &shown));
    Check("project: no frustum",
          !sparks::Project(burst, 0.05f, kCamera, 0.0f, 1.0f, &shown) &&
              !sparks::Project(burst, 0.05f, kCamera, 1.2f, kNan, &shown));
    // Some of them in front of the eye, and some not.
    sparks::Project(At(8.0f, 1.0f, 7), 0.1f, kCamera, 1.2f, 1.0f, &shown);
    seen = 0;
    for (const auto& look : shown.look) {
        seen += look[1] > 0.0f;
    }
    Check("project: only those in front of the eye", seen > 0 && seen < sparks::kSparks);
}

void TestBox() {
    sparks::Shown shown;
    shown.aspect = 1.5f;
    float box[4];
    Check("box: nothing to draw", !sparks::Box(shown, 0, sparks::kSparks, true, box));
    shown.flash[0] = -0.5f;
    shown.flash[2] = 0.1f;
    shown.flash[3] = 1.0f;
    Check("box: round the flash",
          sparks::Box(shown, 0, 8, true, box) &&
              std::fabs(box[0] + 0.5f + 0.1f * sparks::kFlashReach) < 1e-5f &&
              std::fabs(box[3] - 0.1f * sparks::kFlashReach) < 1e-5f);
    Check("box: without it", !sparks::Box(shown, 0, 8, false, box));
    shown.streak[9][0] = -0.2f;
    shown.streak[9][1] = 0.4f;
    shown.streak[9][2] = 0.3f;
    shown.streak[9][3] = -0.1f;
    shown.look[9][0] = 0.01f;
    Check("box: one that is not shown", !sparks::Box(shown, 8, 8, false, box));
    shown.look[9][1] = 0.5f;
    const float reach = 0.01f * sparks::kStreakReach;
    Check("box: both ends of a streak",
          sparks::Box(shown, 8, 8, false, box) && std::fabs(box[0] + 0.2f + reach) < 1e-5f &&
              std::fabs(box[1] + 0.1f + reach) < 1e-5f &&
              std::fabs(box[2] - 0.3f - reach) < 1e-5f &&
              std::fabs(box[3] - 0.4f - reach) < 1e-5f);
    Check("box: only of its own draw", !sparks::Box(shown, 0, 8, false, box) &&
                                           !sparks::Box(shown, 16, 8, false, box));
    shown.look[9][0] = 0.0f;
    Check("box: a thin one is still about a pixel wide",
          sparks::Box(shown, 8, 8, false, box) &&
              std::fabs(box[2] - 0.3f - sparks::kThinnest * sparks::kStreakReach) < 1e-5f);
    shown.streak[9][2] = 40.0f;
    Check("box: not more than the image",
          sparks::Box(shown, 8, 8, false, box) && box[2] == 1.5f && box[0] > -0.3f);
    shown.streak[9][0] = 30.0f;
    Check("box: not outside of the image", !sparks::Box(shown, 8, 8, false, box));
    shown.streak[9][0] = shown.streak[9][2] = kNan;
    Check("box: not an unreadable one", !sparks::Box(shown, 8, 8, false, box));
}

void TestRegion() {
    struct Case {
        float tanH, tanV, aspect, width, height;
        float out[4];
    };
    const Case cases[] = {
        {1.376f, 1.428f, 2560.0f / 1440.0f, 2560, 1440, {0, 0, 2560, 1440}},  // filled
        {1.0f, 1.0f, 1.0f, 1600, 900, {350, 0, 900, 900}},                    // bars at the sides
        {2.0f, 1.0f, 2.0f, 1600, 1000, {0, 100, 1600, 800}},                  // above and below
        {1.2f, 1.5f, 1.0f, 1600, 900, {350, 0, 900, 900}},  // pixels that are not square
    };
    for (const Case& c : cases) {
        float tanH = 0.0f, tanV = 0.0f, out[4];
        cameramath::ImageTangents(c.tanH, c.tanV, c.aspect, c.width, c.height, &tanH, &tanV);
        bool same = sparks::Region(c.tanH, c.tanV, tanH, tanV, c.width, c.height, out);
        for (int k = 0; k < 4; ++k) {
            same = same && std::fabs(out[k] - c.out[k]) < 0.1f;
        }
        Check("region: where the view is in the window", same);
    }
    float out[4];
    Check("region: none if it is unreadable",
          !sparks::Region(0.0f, 1.0f, 1.0f, 1.0f, 100, 100, out) &&
              !sparks::Region(kNan, 1.0f, 1.0f, 1.0f, 100, 100, out) &&
              !sparks::Region(1.0f, 1.0f, 1.0f, 1.0f, 0, 100, out) &&
              !sparks::Region(1.0f, 1.0f, std::numeric_limits<float>::infinity(), 1.0f, 100, 100,
                              out));
    Check("region: never more than the window",
          !sparks::Region(1.0f, 1.0f, 0.5f, 1.0f, 100, 100, out) &&
              !sparks::Region(1.0f, 1.0f, 1.0f, 0.5f, 100, 100, out));
}

void TestPair() {
    sparks::ForPair pair;
    Check("pair: nothing at first", pair.age() < 0.0f && pair.burst().power == 0.0f);
    pair.Update(5, At(1.0f, 1.0f, 1), 0.10f);
    pair.Update(5, At(2.0f, 0.5f, 2), 0.00f);
    Check("pair: the second image shows the same",
          pair.age() == 0.10f && pair.burst().seed == 1 && pair.burst().at[0] == 1.0f);
    pair.Update(6, At(2.0f, 0.5f, 2), 0.02f);
    Check("pair: the next pair does not", pair.age() == 0.02f && pair.burst().seed == 2);
    pair.Update(0, At(3.0f, 1.0f, 3), 0.03f);
    pair.Update(0, At(3.0f, 1.0f, 3), 0.04f);
    Check("pair: without pairs, each image is new", pair.age() == 0.04f);
}

// A stream of bursts: two at once, half each, and the newest two of several.
void TestTwo() {
    const sparks::Burst newer = At(100.0f, 1.0f, 11), older = At(100.0f, 0.6f, 12);
    sparks::Shown one, two, alone;
    sparks::Project(newer, 0.03f, kCamera, 1.2f, 1.0f, &one);
    sparks::Project(older, 0.2f, kCamera, 1.2f, 1.0f, &alone);
    Check("two: shown", sparks::Project(newer, 0.03f, older, 0.2f, kCamera, 1.2f, 1.0f, &two));
    bool even = true, odd = true;
    for (int i = 0; i < sparks::kSparks; ++i) {
        const sparks::Shown& want = i % 2 == 0 ? one : alone;
        for (int k = 0; k < 4; ++k) {
            (i % 2 == 0 ? even : odd) =
                (i % 2 == 0 ? even : odd) && two.streak[i][k] == want.streak[i][k];
        }
    }
    Check("two: half from the newer", even);
    Check("two: half from the older", odd);
    Check("two: the newer one's flash", two.flash[3] == one.flash[3] && two.flash[3] > 0.0f);
    sparks::Shown same;
    sparks::Project(newer, 0.03f, sparks::Burst(), -1.0f, kCamera, 1.2f, 1.0f, &same);
    Check("two: without an older one, as one",
          std::memcmp(&same, &one, sizeof(same)) == 0);
    sparks::Project(sparks::Burst(), -1.0f, older, 0.2f, kCamera, 1.2f, 1.0f, &same);
    Check("two: only the older one", std::memcmp(&same, &alone, sizeof(same)) == 0);

    const sparks::Burst list[4] = {At(1.0f, 1.0f, 1), At(2.0f, 1.0f, 2), At(3.0f, 0.0f, 3),
                                   At(4.0f, 1.0f, 4)};
    const float ages[4] = {0.3f, 0.05f, 0.01f, 0.1f};
    sparks::Burst out[2];
    float outAge[2];
    Check("newest: two of them",
          sparks::Newest(list, ages, 4, out, outAge) == 2 && out[0].seed == 2 &&
              out[1].seed == 4 && outAge[0] == 0.05f && outAge[1] == 0.1f);
    const float old[4] = {0.7f, 0.9f, 0.01f, kNan};
    Check("newest: none that cannot be shown",
          sparks::Newest(list, old, 4, out, outAge) == 0 && outAge[0] < 0.0f &&
              out[0].power == 0.0f);

    sparks::ForPair pair;
    pair.Update(7, newer, 0.03f, older, 0.2f);
    pair.Update(7, At(5.0f, 1.0f, 9), 0.0f, sparks::Burst(), -1.0f);
    Check("two: the second image of a pair shows the same two",
          pair.burst().seed == 11 && pair.older().seed == 12 && pair.olderAge() == 0.2f);
}

void Multiply(const float a[4], const float b[4], float out[4]) {
    out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

// The camera the mod gives the game, against the headset's own directions (OpenXR: +X
// right, +Y up, -Z forward), for each eye. Any mix-up of left and right, or up and down,
// shows here.
void TestAgainstHeadset() {
    float worst = 0.0f;
    int compared = 0;
    for (int i = 0; i < 400; ++i) {
        const float yaw = 0.37f * i, pitch = 0.6f * std::sin(0.71f * i),
                    roll = 0.4f * std::sin(1.3f * i);
        const float qy[4] = {0, std::sin(yaw / 2), 0, std::cos(yaw / 2)};
        const float qx[4] = {std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)};
        const float qz[4] = {0, 0, std::sin(roll / 2), std::cos(roll / 2)};
        float t[4];
        cameramath::HeadSample head;
        Multiply(qy, qx, t);
        Multiply(t, qz, head.orientation);
        head.position[0] = 0.3f * std::sin(0.2f * i);
        head.position[1] = 1.6f + 0.2f * std::cos(0.3f * i);
        head.position[2] = 0.4f * std::sin(0.5f * i);
        cameramath::Recenter origin;
        origin.position[0] = 0.1f;
        origin.position[1] = 1.5f;
        origin.position[2] = -0.2f;
        origin.yaw = 0.8f;
        const float heading = 0.11f * i;
        const float base[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0,
                                -31000.0f, -656000.0f, 4800.0f, 1};
        float centre[16];
        cameramath::ComposeView(base, heading, head, origin, centre);
        for (int eye = 0; eye < 2; ++eye) {
            constexpr float kHalfIpd = 0.032f;
            float camera[16];
            cameramath::EyeView(centre, eye, kHalfIpd, camera);
            const cameramath::HeadSample view = cameramath::EyeSample(head, eye, kHalfIpd);
            // A point in the headset's own space, 0.4 to 1.5 m in front of this eye.
            const float local[3] = {0.35f * std::sin(0.9f * i), 0.3f * std::cos(1.1f * i),
                                    -0.4f - 1.1f * std::fabs(std::sin(0.17f * i))};
            float stage[3], game[3], turned[3];
            cameramath::Rotate(view.orientation, local, stage);
            for (int k = 0; k < 3; ++k) {
                stage[k] += view.position[k] - origin.position[k];
            }
            cameramath::StageToGame(stage, game);
            cameramath::Yaw(heading - origin.yaw, game, turned);
            float world[3];
            for (int k = 0; k < 3; ++k) {
                world[k] = base[12 + k] + turned[k] * 100.0f;
            }
            float shownX = 0.0f, shownY = 0.0f, scale = 0.0f;
            if (!sparks::ToImage(world, camera, 1.428f, &shownX, &shownY, &scale)) {
                Check("headset: a point in front is shown", false);
                continue;
            }
            const float x = local[0] / -local[2] / 1.428f, y = local[1] / -local[2] / 1.428f;
            worst = std::fmax(worst, std::hypot(shownX - x, shownY - y));
            ++compared;
        }
    }
    std::printf("  headset: %d points, up to %.4f of half the height apart\n", compared, worst);
    // The world is far from 0, so numbers there are only good to about 0.06 cm.
    Check("headset: the same place in both eyes", compared == 800 && worst < 0.004f);
}

constexpr UINT kWidth = 256, kHeight = 256;

// Draws on the software device, over a plain blue image, and reads the result back.
bool Render(DXGI_FORMAT format, const sparks::Shown& shown, std::vector<uint8_t>* out) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("FAIL draw: no software device\n");
        return false;
    }
    sparks::Error error;
    if (!sparks::Initialize(device, format, &error)) {
        std::printf("FAIL draw: %s failed (0x%08X)\n", error.step,
                    static_cast<unsigned>(error.result));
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
    image.Width = kWidth;
    image.Height = kHeight;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = format;
    image.SampleDesc = {1, 0};
    image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    const float blue[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    D3D12_CLEAR_VALUE clear{format, {0.0f, 0.0f, 1.0f, 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;  // 1024 bytes a row is aligned
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                              IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image,
                                               D3D12_RESOURCE_STATE_RENDER_TARGET, &clear,
                                               IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer,
                                               D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("FAIL draw: could not set up the test\n");
        return false;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    const D3D12_VIEWPORT viewport{0, 0, kWidth, kHeight, 0, 1};
    const D3D12_RECT scissor{0, 0, kWidth, kHeight};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->ClearRenderTargetView(rtv, blue, 0, nullptr);
    sparks::Draw(list, shown);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = target;
    barrier.Transition.Subresource = 0;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = readback;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {format, kWidth, kHeight, 1, kWidth * 4};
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
        out->resize(kWidth * 4 * kHeight);
        std::memcpy(out->data(), data, out->size());
        readback->Unmap(0, nullptr);
    } else {
        std::printf("FAIL draw: the device did not finish\n");
    }
    sparks::Stop();
    return ok;  // the process ends soon, so the rest is left to it
}

void TestDraw() {
    // One streak up to the right, in the last of the draws, and nothing else.
    sparks::Shown one;
    one.strength = 1.0f;
    one.streak[41][0] = one.streak[41][1] = 0.2f;
    one.streak[41][2] = one.streak[41][3] = 0.6f;
    one.look[41][0] = 0.01f;
    one.look[41][1] = 1.0f;
    // A weak flash on the left, with faint sparks in a corner in all of the draws.
    sparks::Shown flash;
    flash.strength = 1.0f;
    flash.flash[0] = -0.5f;
    flash.flash[2] = 0.2f;
    flash.flash[3] = 0.2f;
    sparks::Shown more = flash;
    for (int i = 0; i < sparks::kSparks; ++i) {
        more.streak[i][0] = more.streak[i][1] = 0.95f;
        more.streak[i][2] = more.streak[i][3] = 0.97f;
        more.look[i][0] = 0.002f;
        more.look[i][1] = 1.0f;
    }
    for (const DXGI_FORMAT format :
         {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM}) {
        std::vector<uint8_t> image;
        const bool drawn = Render(format, one, &image);
        Check("draw: works on the software device", drawn);
        if (!drawn) {
            return;
        }
        const auto pixel = [&image](int x, int y) { return &image[(y * kWidth + x) * 4]; };
        const auto at = [&pixel](float x, float y) {
            return pixel(static_cast<int>(128.0f + x * 128.0f),
                         static_cast<int>(128.0f - y * 128.0f));
        };
        const auto plain = [](const uint8_t* p) {
            return p[0] == 0 && p[1] == 0 && p[2] == 255 && p[3] == 255;
        };
        const int head = at(0.58f, 0.58f)[0], tail = at(0.24f, 0.24f)[0];
        std::printf("  draw: red %d at the head, %d at the tail\n", head, tail);
        Check("draw: brightest at the head", head > 180 && head > tail && tail > 20);
        Check("draw: not its mirror images", plain(at(-0.4f, 0.4f)) && plain(at(0.4f, -0.4f)) &&
                                                 plain(at(-0.4f, -0.4f)));
        Check("draw: not past its ends", plain(at(0.75f, 0.75f)) && plain(at(0.05f, 0.05f)));
        const uint8_t* edge = at(0.43f, 0.40f);
        // White and steel round it (green as high as red), not orange. The background is blue.
        std::printf("  draw: red %d and green %d round it\n", edge[0], edge[1]);
        Check("draw: steel round it, not orange", edge[0] > 8 && edge[1] + 6 >= edge[0]);
        int changed = 0, wrong = 0;
        for (int y = 0; y < static_cast<int>(kHeight); ++y) {
            for (int x = 0; x < static_cast<int>(kWidth); ++x) {
                changed += !plain(pixel(x, y));
                // Light is only added: blue stays full, and so does the image's alpha.
                wrong += pixel(x, y)[2] != 255 || pixel(x, y)[3] != 255;
            }
        }
        std::printf("  draw: %d pixels changed, %d of them wrong\n", changed, wrong);
        Check("draw: a thin streak", changed > 150 && changed < 3500);
        Check("draw: light is only added, and it stays opaque", wrong == 0);

        Check("draw: the flash works", Render(format, flash, &image));
        const std::vector<uint8_t> once = image;
        Check("draw: the flash is where it should be",
              at(-0.5f, 0.0f)[0] > 20 && plain(at(0.5f, 0.0f)));
        Check("draw: the flash with sparks works", Render(format, more, &image));
        bool left = true;
        int corner = 0;
        for (int y = 0; y < static_cast<int>(kHeight); ++y) {
            // What is drawn is another rectangle, so a few are rounded differently (by 1).
            // A second flash would add 76 to 148.
            for (int n = y * kWidth * 4; n < static_cast<int>((y * kWidth + kWidth / 2) * 4);
                 ++n) {
                left = left && std::abs(image[n] - once[n]) <= 1;
            }
            corner += !plain(pixel(250, y));
        }
        Check("draw: the sparks are drawn in the other draws too", corner > 0);
        Check("draw: the flash is drawn once, however many draws there are", left);
        // Its light has gone before the end of what is drawn: there is no edge.
        image = once;
        int edges = 0;
        for (int n = 0; n < 100; ++n) {
            const float a = 0.0628f * static_cast<float>(n);
            const float r = 0.2f * (sparks::kFlashReach - 0.1f);
            edges = std::max(edges, static_cast<int>(
                                        at(-0.5f + r * std::cos(a), r * std::sin(a))[0]));
        }
        std::printf("  draw: red %d at the edge of the flash\n", edges);
        Check("draw: the flash has no hard edge", edges <= 6);

        // A whole burst, 80 cm away.
        sparks::Shown burst;
        sparks::Project(At(80.0f, 1.0f, 3), 0.06f, kCamera, 1.0f, 1.0f, &burst);
        Check("draw: a burst works", Render(format, burst, &image));
        changed = wrong = 0;
        int bright = 0;
        for (size_t i = 0; i + 3 < image.size(); i += 4) {
            changed += !plain(&image[i]);
            bright += image[i] > 150 && image[i + 1] > 100;
            wrong += image[i + 2] != 255 || image[i + 3] != 255;
        }
        std::printf("  draw: a burst changes %d of %d pixels, %d of them bright\n", changed,
                    static_cast<int>(kWidth * kHeight), bright);
        Check("draw: a burst is big and bright", changed > 4000 && bright > 150 && wrong == 0);

        sparks::Shown off = burst;
        off.strength = 0.0f;
        Check("draw: off works", Render(format, off, &image));
        bool same = true;
        for (size_t i = 0; i + 3 < image.size(); i += 4) {
            same = same && plain(&image[i]);
        }
        Check("draw: off changes nothing", same);
    }
    sparks::Error error;
    Check("draw: no device is refused, and says why",
          !sparks::Initialize(nullptr, DXGI_FORMAT_R8G8B8A8_UNORM, &error) &&
              error.step[0] != 0 && FAILED(error.result));
}

// The window's painter has its own pipeline, for its own format. Using one, or stopping it,
// must not change the other one.
void TestTwoPainters() {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        Check("two: a software device", false);
        return;
    }
    sparks::Shown shown;
    sparks::Project(At(80.0f, 1.0f, 3), 0.06f, kCamera, 1.0f, 1.0f, &shown);
    sparks::Painter window;
    sparks::Error error;
    const auto draw = [&] {
        ID3D12CommandAllocator* allocator = nullptr;
        ID3D12GraphicsCommandList* list = nullptr;
        if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                  IID_PPV_ARGS(&allocator))) ||
            FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator,
                                             nullptr, IID_PPV_ARGS(&list)))) {
            return false;
        }
        window.Draw(list, shown);
        return SUCCEEDED(list->Close());
    };
    Check("two: nothing before it is ready", draw());
    Check("two: the window's is ready",
          window.Initialize(device, DXGI_FORMAT_R10G10B10A2_UNORM, &error) &&
              error.step[0] == 0);
    Check("two: a wrong format is refused",
          !sparks::Painter().Initialize(device, DXGI_FORMAT_UNKNOWN, &error) &&
              error.step[0] != 0);
    // Render starts and stops the headset's, for another format.
    std::vector<uint8_t> image;
    Check("two: the headset's draws", Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, &image));
    Check("two: and the window's still works after that", draw());
    window.Stop();
    Check("two: nothing after it was stopped", draw());
    std::vector<uint8_t> again;
    Check("two: the headset's draws the same without it",
          Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, &again) && image == again);
}

}  // namespace

int main() {
    TestPlace();
    TestProject();
    TestBox();
    TestRegion();
    TestPair();
    TestTwo();
    TestAgainstHeadset();
    TestDraw();
    TestTwoPainters();
    std::printf("sparks: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
