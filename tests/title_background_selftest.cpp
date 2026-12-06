// Offline checks for the title's background in the Legends red (src/game/TitleBackground.h,
// render/TitleGrade.cpp, shaders/title_grade.hlsl): title_background.txt, the names behind the
// hashes the research found, the grade, when it is drawn, and the grade drawn on the software
// device (DXIL and DXBC) against the CPU's.
//
//   build\bin\title_background_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/TitleBackground.h"
#include "render/ShaderSet.h"
#include "render/TitleGrade.h"

using namespace tsv::titlebg;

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

bool Near(float a, float b, float tolerance = 1e-5f) { return std::fabs(a - b) <= tolerance; }
bool Near(const Rgb& a, const Rgb& b, float tolerance = 1e-5f) {
    return Near(a.r, b.r, tolerance) && Near(a.g, b.g, tolerance) && Near(a.b, b.b, tolerance);
}

Mode ModeOf(const char* text, int* bad = nullptr) {
    int b = 0;
    const Mode mode = Parse(text, &b).mode;
    if (bad) *bad = b;
    return mode;
}

void TestFile() {
    int bad = -1;
    Check("file: no file is legends (the default)", Settings{}.mode == Mode::Legends);
    Check("file: empty is legends", ModeOf("", &bad) == Mode::Legends && bad == 0);
    Check("file: blank lines are legends", ModeOf("\r\n\n  \t\n", &bad) == Mode::Legends && bad == 0);
    Check("file: game", ModeOf("game", &bad) == Mode::Game && bad == 0);
    Check("file: game with a line end", ModeOf("game\r\n", &bad) == Mode::Game && bad == 0);
    Check("file: any case", ModeOf("  GaMe  ", &bad) == Mode::Game && bad == 0);
    Check("file: legends", ModeOf("legends", &bad) == Mode::Legends && bad == 0);
    Check("file: a comment after the word", ModeOf("game # the katana in the grass", &bad) == Mode::Game && bad == 0);
    Check("file: a comment line changes nothing", ModeOf("# game", &bad) == Mode::Legends && bad == 0);
    Check("file: the last word wins", ModeOf("game\nlegends\n", &bad) == Mode::Legends && bad == 0);
    Check("file: and the other way", ModeOf("legends\ngame\n", &bad) == Mode::Game && bad == 0);
    Check("file: an unknown word is counted and changes nothing",
          ModeOf("red\n", &bad) == Mode::Legends && bad == 1);
    Check("file: two words on a line are not understood",
          ModeOf("game legends\n", &bad) == Mode::Legends && bad == 1);
    Check("file: a word that only starts the same is not it",
          ModeOf("games\nlegend\n", &bad) == Mode::Legends && bad == 2);
    Check("file: names", std::string(ModeName(Mode::Legends)) == "legends" &&
                             std::string(ModeName(Mode::Game)) == "game");
}

// The hashes the research matched (docs/MAIN-MENU.md, "The Legends background"): the name
// hash is +0x4E0870's (MainMenu.h NameHash).
void TestNames() {
    using tsv::mainmenu::NameHash;
    Check("names: the title world is ghost_title", NameHash("ghost_title") == tsv::mainmenu::kTitleWorldHash);
    Check("names: Legends' menu mission is m_lm_menu", NameHash("m_lm_menu") == kLegendsMenuMissionHash);
    Check("names: and its task t_menu", NameHash("t_menu") == kLegendsMenuTaskHash);
    Check("names: the training mission next to it is m_lm_training",
          NameHash("m_lm_training") == 0x3654F4D5FBD66BC4ull);
    Check("names: Legends' menu is in the island", std::string(kLegendsMenuWorld) == "tsu" &&
                                                       NameHash(kLegendsMenuWorld) == 0x123C28ull);
    Check("names: none of them is the title world",
          kLegendsMenuMissionHash != tsv::mainmenu::kTitleWorldHash &&
              NameHash(kLegendsMenuWorld) != tsv::mainmenu::kTitleWorldHash);
}

void TestGrade() {
    const Rgb black = Grade({0.0f, 0.0f, 0.0f});
    const Rgb white = Grade({1.0f, 1.0f, 1.0f});
    Check("grade: black is the ink colour", Near(black, kStops[0]));
    Check("grade: white is the warm white", Near(white, kStops[3]));
    Check("grade: the menu's white text stays near white", white.r >= 0.99f && white.g >= 0.85f && white.b >= 0.8f);
    Check("grade: below the black point is all ink", Near(Grade({0.03f, 0.03f, 0.03f}), kStops[0]));
    Check("grade: above the white point is all white", Near(Grade({0.9f, 0.9f, 0.9f}), kStops[3]));
    // A third and two thirds of the way are the two reds.
    const float third = kBlack + (kWhite - kBlack) / 3.0f;
    const float twoThirds = kBlack + (kWhite - kBlack) * 2.0f / 3.0f;
    Check("grade: a third of the way is the deep red", Near(Grade({third, third, third}), kStops[1], 1e-4f));
    Check("grade: two thirds of the way is the Legends red",
          Near(Grade({twoThirds, twoThirds, twoThirds}), kStops[2], 1e-4f));
    // Red everywhere, darker to lighter, whatever the colour came in as.
    bool red = true, rising = true;
    float last = -1.0f;
    for (int i = 0; i <= 100; ++i) {
        const float v = i / 100.0f;
        const Rgb g = Grade({v, v, v});
        red = red && g.r >= g.g && g.r >= g.b;
        const float y = Luma(g);
        rising = rising && y >= last - 1e-6f;
        last = y;
    }
    Check("grade: red is the strongest channel everywhere", red);
    Check("grade: lighter in, lighter out", rising);
    Check("grade: the middle is clearly red, not grey",
          Grade({0.45f, 0.45f, 0.45f}).r > 4.0f * Grade({0.45f, 0.45f, 0.45f}).g);
    // Only the luma counts: a green and a grey of the same luma come out the same.
    const Rgb green{0.1f, 0.6f, 0.1f};
    const float y = Luma(green);
    Check("grade: by the luma only", Near(Grade(green), Grade({y, y, y}), 1e-5f));
    Check("grade: the luma's weights", Near(Luma({1.0f, 0.0f, 0.0f}), 0.2126f) &&
                                           Near(Luma({0.0f, 1.0f, 0.0f}), 0.7152f) &&
                                           Near(Luma({0.0f, 0.0f, 1.0f}), 0.0722f) &&
                                           Near(Luma({1.0f, 1.0f, 1.0f}), 1.0f));
    Check("grade: the points in order", kBlack >= 0.0f && kBlack < kWhite && kWhite <= 1.0f);

    const GradeConstants k = Constants();
    bool packed = true;
    for (int i = 0; i < 4; ++i) {
        packed = packed && k.stops[i][0] == kStops[i].r && k.stops[i][1] == kStops[i].g &&
                 k.stops[i][2] == kStops[i].b && k.stops[i][3] == 1.0f;
    }
    Check("constants: the four colours", packed);
    Check("constants: the black and white points", k.params[0] == kBlack && k.params[1] == kWhite &&
                                                       k.params[2] == 0.0f && k.params[3] == 0.0f);
}

void TestWhen() {
    const uint64_t title = tsv::mainmenu::kTitleWorldHash;
    const uint64_t island = tsv::mainmenu::NameHash("tsu");
    Check("when: legends on the title, on the screen", GradeOn(Mode::Legends, true, true, title, false));
    Check("when: not with game", !GradeOn(Mode::Game, true, true, title, false));
    Check("when: not when the checks failed", !GradeOn(Mode::Legends, false, true, title, false));
    Check("when: not when the world could not be read", !GradeOn(Mode::Legends, true, false, title, false));
    Check("when: not in the island (gameplay, the pause menu, Legends' own menu)",
          !GradeOn(Mode::Legends, true, true, island, false) &&
              !GradeOn(Mode::Legends, true, true, kLegendsMenuMissionHash, false));
    Check("when: not before any world (0) or after one is cleared (-1)",
          !GradeOn(Mode::Legends, true, true, 0, false) &&
              !GradeOn(Mode::Legends, true, true, ~0ull, false));
    Check("when: never an image shown from the head", !GradeOn(Mode::Legends, true, true, title, true));
}

// --- The grade drawn on the software device ---------------------------------------------------

constexpr UINT kWidth = 64, kHeight = 4;  // 256 bytes a row: aligned for the copies

// The input: row 0 a grey ramp, row 1 a red ramp, row 2 a green ramp, row 3 a blue ramp.
std::vector<uint8_t> Input() {
    std::vector<uint8_t> image(kWidth * kHeight * 4);
    for (UINT y = 0; y < kHeight; ++y) {
        for (UINT x = 0; x < kWidth; ++x) {
            const uint8_t v = static_cast<uint8_t>((x * 255) / (kWidth - 1));
            uint8_t* p = &image[(y * kWidth + x) * 4];
            p[0] = (y == 0 || y == 1) ? v : 0;
            p[1] = (y == 0 || y == 2) ? v : 0;
            p[2] = (y == 0 || y == 3) ? v : 0;
            p[3] = static_cast<uint8_t>(255 - x);  // the alpha is passed through
        }
    }
    return image;
}

ID3D12RootSignature* SameRoot(ID3D12Device* device) {
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    D3D12_ROOT_PARAMETER parameters[2]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants.Num32BitValues = 20;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable.NumDescriptorRanges = 1;
    parameters[1].DescriptorTable.pDescriptorRanges = &range;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 2;
    rootDesc.pParameters = parameters;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    ID3DBlob* blob = nullptr;
    ID3D12RootSignature* root = nullptr;
    if (FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr)) ||
        FAILED(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                           IID_PPV_ARGS(&root)))) {
        return nullptr;
    }
    return root;
}

// Draws the grade of Input() on the software device and reads it back.
bool Render(bool dxbc, std::vector<uint8_t>* out) {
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
    if (dxbc) {
        // The DXBC form, as a device that refuses the DXIL gets it (render/ShaderSet.h).
        ID3D12RootSignature* root = SameRoot(device);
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
        const HRESULT hr = root ? tsv::shaders::CreatePipelineAs(device, desc, "title_grade",
                                                                 tsv::shaders::Kind::Dxbc, &pso, &step)
                                : E_FAIL;
        Check("draw: the DXBC form compiles and makes a pipeline", SUCCEEDED(hr) && pso);
        if (FAILED(hr)) std::printf("  DXBC: %s failed (0x%08X)\n", step, static_cast<unsigned>(hr));
        if (pso) pso->Release();
    }
    tsv::titlegrade::Error error;
    if (!tsv::titlegrade::Initialize(device, format, &error)) {
        std::printf("FAIL draw: %s failed (0x%08X)\n", error.step, static_cast<unsigned>(error.result));
        return false;
    }
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12DescriptorHeap* srvHeap = nullptr;
    ID3D12Resource* source = nullptr;
    ID3D12Resource* upload = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Fence* fence = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1,
                                       D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, up{D3D12_HEAP_TYPE_UPLOAD},
        back{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC image{};
    image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    image.Width = kWidth;
    image.Height = kHeight;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = format;
    image.SampleDesc = {1, 0};
    D3D12_RESOURCE_DESC rt = image;
    rt.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{format, {0.0f, 0.0f, 0.0f, 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap))) ||
        FAILED(device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&srvHeap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image,
                                               D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&source))) ||
        FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &buffer,
                                               D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &rt,
                                               D3D12_RESOURCE_STATE_RENDER_TARGET, &clear, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("FAIL draw: could not set up the test\n");
        return false;
    }
    const std::vector<uint8_t> input = Input();
    void* mapped = nullptr;
    if (FAILED(upload->Map(0, nullptr, &mapped))) {
        std::printf("FAIL draw: could not fill the input\n");
        return false;
    }
    std::memcpy(mapped, input.data(), input.size());
    upload->Unmap(0, nullptr);

    const D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{0, {format, kWidth, kHeight, 1, kWidth * 4}};
    D3D12_TEXTURE_COPY_LOCATION into{}, fromUpload{};
    into.pResource = source;
    into.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    fromUpload.pResource = upload;
    fromUpload.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    fromUpload.PlacedFootprint = footprint;
    list->CopyTextureRegion(&into, 0, 0, 0, &fromUpload, nullptr);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = source;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    list->ResourceBarrier(1, &barrier);

    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = format;
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(source, &view, srvHeap->GetCPUDescriptorHandleForHeapStart());
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    const D3D12_VIEWPORT viewport{0, 0, kWidth, kHeight, 0, 1};
    const D3D12_RECT scissor{0, 0, kWidth, kHeight};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    ID3D12DescriptorHeap* heaps[] = {srvHeap};
    list->SetDescriptorHeaps(1, heaps);
    tsv::titlegrade::Draw(list, srvHeap->GetGPUDescriptorHandleForHeapStart(), Constants());

    barrier.Transition.pResource = target;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = readback;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint = footprint;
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
    tsv::titlegrade::Stop();
    return ok;  // the process ends soon, so the rest is left to it
}

void TestDraw(bool dxbc) {
    std::vector<uint8_t> drawn;
    if (!Render(dxbc, &drawn)) {
        Check(dxbc ? "draw (DXBC run): drawn" : "draw: drawn", false);
        return;
    }
    const std::vector<uint8_t> input = Input();
    int worst = 0, worstAt = -1;
    bool alpha = true;
    for (UINT i = 0; i < kWidth * kHeight; ++i) {
        const uint8_t* in = &input[i * 4];
        const uint8_t* got = &drawn[i * 4];
        const Rgb want = Grade({in[0] / 255.0f, in[1] / 255.0f, in[2] / 255.0f});
        const float wanted[3] = {want.r, want.g, want.b};
        for (int c = 0; c < 3; ++c) {
            const int d = std::abs(static_cast<int>(got[c]) - static_cast<int>(std::lround(wanted[c] * 255.0f)));
            if (d > worst) {
                worst = d;
                worstAt = static_cast<int>(i);
            }
        }
        alpha = alpha && got[3] == in[3];
    }
    Check("draw: the shader's grade is the CPU's (within 2 of 255)", worst <= 2);
    if (worst > 2) std::printf("  worst %d at pixel %d\n", worst, worstAt);
    Check("draw: the image's alpha is kept", alpha);
    // The grey ramp's ends: ink on the left, warm white on the right; red in the middle.
    const uint8_t* left = &drawn[0];
    const uint8_t* right = &drawn[(kWidth - 1) * 4];
    const uint8_t* middle = &drawn[(kWidth / 2) * 4];
    Check("draw: black becomes ink", left[0] <= 12 && left[1] <= 4 && left[2] <= 6);
    Check("draw: white stays near white", right[0] >= 250 && right[1] >= 230 && right[2] >= 220);
    Check("draw: the middle is red", middle[0] > 120 && middle[0] > 4 * middle[1] && middle[0] > 4 * middle[2]);
    Check("draw: the build has its DXIL", tsv::shaders::HasDxil("title_grade"));
}

}  // namespace

int main() {
    TestFile();
    TestNames();
    TestGrade();
    TestWhen();
    TestDraw(false);
    TestDraw(true);
    tsv::titlegrade::Error error;
    Check("draw: no device is refused, and says why",
          !tsv::titlegrade::Initialize(nullptr, DXGI_FORMAT_R8G8B8A8_UNORM, &error) && error.step[0] != 0 &&
              FAILED(error.result) && !tsv::titlegrade::Ready());
    std::printf("title_background: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
