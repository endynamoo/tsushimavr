// Offline checks for the scabbard's highlight: where it goes (src/render/GlowMath.h), and
// that it really draws (src/render/Highlight.cpp, on Windows' software device).
//
//   build\bin\highlight_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "game/CameraMath.h"
#include "render/Highlight.h"
#include "render/ShaderSet.h"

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

bool Close(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

// A camera at the origin that looks along +X, with +Y on its left and +Z up.
constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

glow::Line LineAt(float x, float y, float z, float dy, float dz) {
    glow::Line line;
    line.strength = 1.0f;
    for (int i = 0; i < glow::kPoints; ++i) {
        line.point[i][0] = x;
        line.point[i][1] = y + dy * i;
        line.point[i][2] = z + dz * i;
    }
    return line;
}

void TestProject() {
    glow::Glow out;
    Check("project: shown", glow::Project(LineAt(100, 0, 0, -10, 0), kCamera, 1.2f, 1.0f, &out));
    Check("project: ahead is the middle", Close(out.point[0][0], 0, 1e-5f) &&
                                              Close(out.point[0][1], 0, 1e-5f));
    Check("project: his right is +X", out.point[8][0] > 0.5f);
    glow::Project(LineAt(100, 0, 0, 0, 10), kCamera, 1.2f, 1.0f, &out);
    Check("project: up is +Y", out.point[8][1] > 0.5f && Close(out.point[8][0], 0, 1e-5f));
    glow::Project(LineAt(100, -120, 100, 0, 0.001f), kCamera, 1.2f, 1.0f, &out);
    Check("project: the corner is at the edges",
          Close(out.point[0][0], out.aspect, 1e-4f) && Close(out.point[0][1], 1, 1e-4f));
    Check("project: the size", Close(out.point[0][2], glow::kRadius / 100.0f, 1e-5f));
    // Half the width of Jin's scabbard in its box is 2.5 cm, with its fittings.
    Check("project: no thicker than the scabbard", glow::kRadius <= 2.5f);
    bool fades = out.point[0][3] == 1.0f;
    for (int i = 1; i < glow::kPoints; ++i) {
        fades = fades && out.point[i][3] < out.point[i - 1][3] + 1e-6f && out.point[i][3] > 0.0f;
    }
    Check("project: brightest at the mouth, and never gone", fades);

    Check("project: nothing behind him",
          !glow::Project(LineAt(-100, 0, 0, 1, 0), kCamera, 1.2f, 1.0f, &out) &&
              out.strength == 0.0f);
    glow::Line half = LineAt(100, 0, 0, 1, 0);
    for (int i = 4; i < glow::kPoints; ++i) {
        half.point[i][0] = -50.0f;
    }
    Check("project: only the part in front",
          glow::Project(half, kCamera, 1.2f, 1.0f, &out) && out.point[3][3] > 0.0f &&
              out.point[4][3] == 0.0f);
    glow::Line bad = LineAt(100, 0, 0, 1, 0);
    bad.point[2][1] = std::numeric_limits<float>::quiet_NaN();
    Check("project: an unreadable point is left out",
          glow::Project(bad, kCamera, 1.2f, 1.0f, &out) && out.point[2][3] == 0.0f &&
              out.point[1][3] > 0.0f);
    glow::Line off = LineAt(100, 0, 0, 1, 0);
    off.strength = 0.0f;
    Check("project: off is off", !glow::Project(off, kCamera, 1.2f, 1.0f, &out));
    Check("project: no frustum, no highlight",
          !glow::Project(LineAt(100, 0, 0, 1, 0), kCamera, 0.0f, 1.0f, &out));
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
            glow::Line line;
            line.strength = 1.0f;
            for (int n = 0; n < glow::kPoints; ++n) {
                for (int k = 0; k < 3; ++k) {
                    line.point[n][k] = base[12 + k] + turned[k] * 100.0f;
                }
            }
            glow::Glow out;
            if (!glow::Project(line, camera, 1.376f, 1.428f, &out)) {
                Check("headset: a point in front is shown", false);
                continue;
            }
            const float x = local[0] / -local[2] / 1.428f, y = local[1] / -local[2] / 1.428f;
            worst = std::fmax(worst, std::hypot(out.point[0][0] - x, out.point[0][1] - y));
            ++compared;
        }
    }
    std::printf("  headset: %d points, up to %.4f of half the height apart\n", compared, worst);
    // The world is far from 0, so numbers there are only good to about 0.06 cm.
    Check("headset: the same place in both eyes", compared == 800 && worst < 0.004f);
}

void TestFade() {
    glow::Fade fade;
    float last = 0.0f, step = 0.0f;
    for (int i = 0; i < 30; ++i) {
        const float now = fade.Update(true, 1.0f / 72.0f);
        step = std::fmax(step, now - last);
        last = now;
    }
    Check("fade: comes on fully", last == 1.0f);
    Check("fade: gently", step < 0.25f);
    for (int i = 0; i < 30; ++i) {
        last = fade.Update(false, 1.0f / 72.0f);
    }
    Check("fade: and goes off", last == 0.0f);
    fade.Update(true, 0.1f);
    Check("fade: off after a load", fade.Update(true, 5.0f) == 0.0f);
    Check("fade: an unreadable time is off",
          fade.Update(true, std::numeric_limits<float>::quiet_NaN()) == 0.0f);
}

constexpr UINT kWidth = 256, kHeight = 256;

// Draws on the software device, over a plain blue image, and reads the result back.
bool Render(DXGI_FORMAT format, const glow::Glow& glow, std::vector<uint8_t>* out) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("FAIL draw: no software device\n");
        return false;
    }
    highlight::Error error;
    if (!highlight::Initialize(device, format, &error)) {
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
    highlight::Draw(list, glow);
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
    highlight::Stop();
    return ok;  // the process ends soon, so the rest is left to it
}

void TestDraw() {
    // 1 m away, from the middle to the right and up: the top right quarter of the image.
    glow::Glow glow;
    glow::Project(LineAt(100, 0, 0, -8, 8), kCamera, 1.0f, 1.0f, &glow);
    for (const DXGI_FORMAT format :
         {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM}) {
        std::vector<uint8_t> image;
        const bool drawn = Render(format, glow, &image);
        Check("draw: works on the software device", drawn);
        if (!drawn) {
            return;
        }
        const auto pixel = [&image](int x, int y) { return &image[(y * kWidth + x) * 4]; };
        const auto plain = [](const uint8_t* p) {
            return p[0] == 0 && p[1] == 0 && p[2] == 255 && p[3] == 255;
        };
        // (0.32, 0.32) is the middle of the line. Row 0 is the top of the image.
        const uint8_t* on = pixel(128 + 41, 127 - 41);
        const uint8_t* mouthPixel = pixel(128 + 3, 127 - 3);
        Check("draw: orange at the mouth", mouthPixel[0] > 20 && mouthPixel[0] > mouthPixel[1] &&
                                               mouthPixel[2] < 250);
        Check("draw: and still lit half way along", !plain(on) && on[0] > on[1]);
        Check("draw: not its mirror images", plain(pixel(128 - 41, 127 - 41)) &&
                                                 plain(pixel(128 + 41, 127 + 41)) &&
                                                 plain(pixel(128 - 41, 127 + 41)));
        Check("draw: nothing in the corners",
              plain(pixel(2, 2)) && plain(pixel(253, 2)) && plain(pixel(2, 253)) &&
                  plain(pixel(253, 253)));
        int changed = 0, wrong = 0;
        for (int y = 0; y < static_cast<int>(kHeight); ++y) {
            for (int x = 0; x < static_cast<int>(kWidth); ++x) {
                const uint8_t* p = pixel(x, y);
                if (plain(p)) {
                    continue;
                }
                ++changed;
                // The line is x = y, from 0 to 0.64. It wraps the scabbard, and its soft
                // edge ends at 1.5 radiuses (it was 2.5, and too big).
                const float u = (x + 0.5f) / 128.0f - 1.0f, v = 1.0f - (y + 0.5f) / 128.0f;
                const float t = std::fmax(0.0f, std::fmin(0.64f, (u + v) / 2.0f));
                wrong += std::hypot(u - t, v - t) > 1.5f * glow::kRadius / 100.0f + 0.01f;
                wrong += p[3] != 255;  // the image's own alpha has to stay
            }
        }
        std::printf("  draw: %d of %d pixels changed, %d of them wrong\n", changed,
                    static_cast<int>(kWidth * kHeight), wrong);
        Check("draw: a thin band only", changed > 200 && changed < 1600);
        // Brightest at the mouth (the first point), then fading along the scabbard, and
        // never hiding what is under it. Blue is what shows through.
        const auto strongest = [&pixel](float along) {
            int most = 0;
            const int cx = static_cast<int>(128.0f + along * 128.0f);
            const int cy = static_cast<int>(127.0f - along * 128.0f);
            for (int dy = -5; dy <= 5; ++dy) {
                for (int dx = -5; dx <= 5; ++dx) {
                    most = std::max(most, static_cast<int>(pixel(cx + dx, cy + dy)[0]));
                }
            }
            return most;
        };
        const int mouth = strongest(0.03f), middle = strongest(0.32f), tip = strongest(0.60f);
        int leastBlue = 255;
        for (size_t i = 0; i + 3 < image.size(); i += 4) {
            leastBlue = std::min(leastBlue, static_cast<int>(image[i + 2]));
        }
        std::printf("  draw: red %d at the mouth, %d in the middle, %d at the tip; blue %d or "
                    "more\n", mouth, middle, tip, leastBlue);
        Check("draw: brightest at the mouth", mouth > 1.4f * middle && middle >= tip);
        Check("draw: still there along the scabbard", tip > 10);
        Check("draw: never hides what is under it", leastBlue > 110);
        Check("draw: only near the line, and opaque", wrong == 0);

        glow::Glow off = glow;
        off.strength = 0.0f;
        Check("draw: off works", Render(format, off, &image));
        bool same = true;
        for (size_t i = 0; i + 3 < image.size(); i += 4) {
            same = same && plain(&image[i]);
        }
        Check("draw: off changes nothing", same);
    }
    highlight::Error error;
    Check("draw: no device is refused, and says why",
          !highlight::Initialize(nullptr, DXGI_FORMAT_R8G8B8A8_UNORM, &error) &&
              error.step[0] != 0 && FAILED(error.result));
}

// The mod's shaders are built in as signed DXIL (render/ShaderSet.h): a tester's NVIDIA
// driver overflowed its compiler's stack on the DXBC ones (2026-12-03).
void TestShaderSet() {
    for (const char* name : {"xr_blit", "xr_panel", "highlight", "sparks"}) {
        char label[96];
        std::snprintf(label, sizeof(label), "shaders: %s is built in as signed DXIL", name);
        Check(label, tsv::shaders::HasDxil(name) && tsv::shaders::DxilSigned(name));
    }
    Check("shaders: an unknown one has none", !tsv::shaders::HasDxil("nothing"));
    Check("shaders: the tests use DXIL (no dxbc_shaders.txt here)", !tsv::shaders::PreferDxbc());
}

}  // namespace

int main() {
    TestShaderSet();
    TestProject();
    TestAgainstHeadset();
    TestFade();
    TestDraw();
    std::printf("highlight: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
