// Offline checks for upscale.txt (render/Upscale.h, render/FfxApi.h, shaders/xr_blit_sharp.hlsl,
// docs/UPSCALE.md): the file's words, RCAS on the CPU, the game's settings advice, the FidelityFX
// layouts, and the sharpened blit drawn on the software device (DXIL and DXBC) against the CPU.
//
//   build\bin\upscale_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "render/FfxApi.h"
#include "render/ShaderSet.h"
#include "render/Upscale.h"

using namespace tsv::upscale;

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

bool Near(float a, float b, float within = 1e-4f) { return std::fabs(a - b) <= within; }

void TestParse() {
    Check("parse: empty is off", Parse("").mode == Mode::Off && Parse("").understood);
    Check("parse: off", Parse("off\n").mode == Mode::Off);
    const Settings s = Parse("sharpen 0.7\n");
    Check("parse: sharpen 0.7", s.mode == Mode::Sharpen && Near(s.sharpen, 0.7f));
    Check("parse: sharpen alone is 0.5", Near(Parse("sharpen").sharpen, kDefaultSharpen));
    Check("parse: clamped", Near(Parse("sharpen 3").sharpen, 1.0f) && Near(Parse("sharpen -1").sharpen, 0.0f));
    Check("parse: any case, comments", Near(Parse("# mine\nSHARPEN 0.25 # light\n").sharpen, 0.25f));
    const Settings f = Parse("fsr");
    Check("parse: fsr alone has no sharpening", f.mode == Mode::Fsr && f.sharpen == 0.0f && f.understood);
    const Settings fs = Parse("fsr sharpen 0.3\n");
    Check("parse: fsr sharpen 0.3", fs.mode == Mode::Fsr && Near(fs.sharpen, 0.3f));
    Check("parse: fsr sharpen alone", Near(Parse("fsr sharpen").sharpen, kDefaultSharpen));
    for (const char* bad : {"sharp 1", "sharpen x", "sharpen 0.5 more", "fsr blur", "dlss", "sharpen nan"}) {
        const Settings b = Parse(bad);
        char label[64];
        std::snprintf(label, sizeof(label), "parse: '%s' is not understood, off", bad);
        Check(label, b.mode == Mode::Off && !b.understood && b.sharpen == 0.0f);
    }
}

void TestRcas() {
    const Rgb grey{0.5f, 0.5f, 0.5f};
    const Rgb flat = Rcas(grey, grey, grey, grey, grey, 1.0f);
    Check("rcas: a flat area stays flat", Near(flat.r, 0.5f) && Near(flat.g, 0.5f) && Near(flat.b, 0.5f));
    const Rgb black{}, white{1, 1, 1};
    const Rgb b = Rcas(black, black, black, black, black, 1.0f);
    const Rgb w = Rcas(white, white, white, white, white, 1.0f);
    Check("rcas: black and white stay (no 0/0)", Near(b.r, 0.0f) && Near(w.r, 1.0f) && std::isfinite(b.g) &&
                                                     std::isfinite(w.g));
    // A soft edge: a lighter pixel next to darker ones gets lighter, never past the range.
    const Rgb dark{0.3f, 0.3f, 0.3f}, mid{0.5f, 0.5f, 0.5f}, light{0.7f, 0.7f, 0.7f};
    const Rgb up = Rcas(mid, dark, light, light, mid, 1.0f);
    Check("rcas: a pixel brighter than its neighbours gets brighter", up.r > 0.7f && up.r <= 1.0f);
    const Rgb half = Rcas(mid, dark, light, light, mid, 0.5f);
    Check("rcas: half the strength is between", half.r > 0.7f && half.r < up.r);
    const Rgb none = Rcas(mid, dark, light, light, mid, 0.0f);
    Check("rcas: strength 0 is the pixel", Near(none.r, 0.7f));
    // A lone bright pixel: pushed up to exactly the top of the range, not past it (worked by
    // hand: hitMax = (1 - 0.7) / (4 * 0.3 - 4), the pixel (lobe * 1.2 + 0.7) / (4 * lobe + 1) = 1).
    const Rgb spike = Rcas(dark, dark, light, dark, dark, 1.0f);
    Check("rcas: a lone bright pixel goes to the top of the range, no further", Near(spike.r, 1.0f, 1e-3f));
    const SharpConstants c = Constants(0.6f, 2560, 1440);
    Check("constants: strength and texel", Near(c.values[0], 0.6f) && Near(c.values[1], 1.0f / 2560.0f, 1e-9f) &&
                                               Near(c.values[2], 1.0f / 1440.0f, 1e-9f) && c.values[3] == 0.0f);
    Check("constants: clamped, and no size is 0", Constants(4.0f, 0, 0).values[0] == 1.0f &&
                                                      Constants(4.0f, 0, 0).values[1] == 0.0f);
}

void TestAdvice() {
    Check("advice: SMAA with pairs is fine", Advice(1, 0, true, false, Mode::Sharpen)[0] == 0);
    Check("advice: FSR native AA with pairs warns", Advice(5, 0, true, false, Mode::Off)[0] != 0);
    Check("advice: FSR native AA in mono is fine", Advice(5, 0, false, false, Mode::Fsr)[0] == 0);
    Check("advice: FSR under native stereo is fine", Advice(5, 0, true, true, Mode::Fsr)[0] == 0);
    Check("advice: fsr asked with SMAA says so",
          std::strstr(Advice(1, 0, false, false, Mode::Fsr), "does not use FSR") != nullptr);
    Check("advice: the upscaler FSR is FSR", Advice(1, 2, false, false, Mode::Fsr)[0] == 0);
    Check("advice: names", std::strcmp(GameAaName(5), "FSR native AA") == 0 &&
                               std::strcmp(GameUpscalerName(2), "FSR") == 0 &&
                               std::strcmp(GameAaName(9), "?") == 0);
    Check("advice: temporal", !GameTemporal(1, 0) && !GameTemporal(0, 0) && GameTemporal(5, 0) &&
                                  GameTemporal(3, 0) && GameTemporal(1, 2));
}

void TestFfx() {
    namespace ffx = tsv::ffx;
    ffx::DispatchDescUpscale d{};
    d.header.type = ffx::kDispatchUpscale;
    d.renderSize = {2560, 1440};
    d.upscaleSize = {2560, 1440};
    d.jitterOffset = {0.25f, -0.4f};
    Check("ffx: a real dispatch reads as one", ffx::Plausible(d));
    ffx::DispatchDescUpscale wrong = d;
    wrong.renderSize = {0, 7};
    Check("ffx: nonsense sizes do not", !ffx::Plausible(wrong));
    wrong = d;
    wrong.header.type = ffx::kCreateContextUpscale;
    Check("ffx: another type does not", !ffx::Plausible(wrong));
    wrong = d;
    wrong.jitterOffset.x = 1e9f;
    Check("ffx: a jitter past two pixels does not", !ffx::Plausible(wrong));
    Check("ffx: the upscale effect's ids", (ffx::kDispatchUpscale & ffx::kEffectMask) == ffx::kEffectUpscale &&
                                               (ffx::kCreateContextUpscale & ffx::kEffectMask) == ffx::kEffectUpscale);
}

// --- The sharpened blit on the software device -------------------------------------------------

constexpr UINT kWidth = 64, kHeight = 8;  // 256 bytes a row

// A test card: a vertical edge, a checker, a ramp, a dot, and coloured bars.
std::vector<uint8_t> Input() {
    std::vector<uint8_t> image(kWidth * kHeight * 4);
    for (UINT y = 0; y < kHeight; ++y) {
        for (UINT x = 0; x < kWidth; ++x) {
            uint8_t* p = &image[(y * kWidth + x) * 4];
            uint8_t v;
            if (x < 16) v = x < 8 ? 60 : 190;                      // an edge
            else if (x < 32) v = ((x + y) & 1) ? 200 : 40;          // a checker
            else if (x < 48) v = static_cast<uint8_t>(x * 4);       // a ramp
            else v = (x == 55 && y == 4) ? 255 : 128;               // a dot
            p[0] = v;
            p[1] = static_cast<uint8_t>(y < 4 ? v : 255 - v);
            p[2] = static_cast<uint8_t>(x * 3);
            p[3] = static_cast<uint8_t>(255 - y);
        }
    }
    return image;
}

// The CPU's sharpened image, sampled at the pixel centres (clamped edges, as the sampler).
std::vector<uint8_t> Expected(const std::vector<uint8_t>& in, float strength) {
    const auto at = [&](int x, int y) {
        x = x < 0 ? 0 : (x >= static_cast<int>(kWidth) ? kWidth - 1 : x);
        y = y < 0 ? 0 : (y >= static_cast<int>(kHeight) ? kHeight - 1 : y);
        const uint8_t* p = &in[(y * kWidth + x) * 4];
        return Rgb{p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f};
    };
    std::vector<uint8_t> out(in.size());
    for (int y = 0; y < static_cast<int>(kHeight); ++y) {
        for (int x = 0; x < static_cast<int>(kWidth); ++x) {
            const Rgb c = Rcas(at(x, y - 1), at(x - 1, y), at(x, y), at(x + 1, y), at(x, y + 1), strength);
            uint8_t* p = &out[(y * kWidth + x) * 4];
            p[0] = static_cast<uint8_t>(std::lround(c.r * 255.0f));
            p[1] = static_cast<uint8_t>(std::lround(c.g * 255.0f));
            p[2] = static_cast<uint8_t>(std::lround(c.b * 255.0f));
            p[3] = in[(y * kWidth + x) * 4 + 3];
        }
    }
    return out;
}

// The blit's root signature (HeadTracking.cpp CreateBlitRoot): t0, b1 45 values, b2 16 values,
// a linear clamp sampler.
ID3D12RootSignature* BlitRoot(ID3D12Device* device) {
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
    D3D12_ROOT_PARAMETER parameter[3]{};
    parameter[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter[0].DescriptorTable = {1, &range};
    parameter[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[1].Constants = {1, 0, 45};
    parameter[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[2].Constants = {2, 0, 16};
    parameter[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC desc{3, parameter, 1, &sampler,
                                   D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    ID3DBlob* blob = nullptr;
    ID3D12RootSignature* root = nullptr;
    if (SUCCEEDED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr))) {
        device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root));
        blob->Release();
    }
    return root;
}

// Draws Input() through `shader` at its own size and reads it back.
bool Render(const char* shader, tsv::shaders::Kind kind, float strength, std::vector<uint8_t>* out,
            const float* constants = nullptr) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("  no software device\n");
        return false;
    }
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    ID3D12RootSignature* root = BlitRoot(device);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = root;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    ID3D12PipelineState* state = nullptr;
    const char* step = "";
    const HRESULT made = root ? tsv::shaders::CreatePipelineAs(device, pso, shader, kind, &state, &step) : E_FAIL;
    if (FAILED(made)) {
        std::printf("  %s as %s: %s failed (0x%08X)\n", shader, tsv::shaders::KindName(kind), step,
                    static_cast<unsigned>(made));
        return false;
    }
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12DescriptorHeap* srvHeap = nullptr;
    ID3D12Resource *source = nullptr, *upload = nullptr, *target = nullptr, *readback = nullptr;
    ID3D12Fence* fence = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1,
                                       D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, up{D3D12_HEAP_TYPE_UPLOAD}, back{D3D12_HEAP_TYPE_READBACK};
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
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr, IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap))) ||
        FAILED(device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&srvHeap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&source))) ||
        FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_GENERIC_READ,
                                               nullptr, IID_PPV_ARGS(&upload))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &rt, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                               &clear, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("  could not set up the test\n");
        return false;
    }
    const std::vector<uint8_t> input = Input();
    void* mapped = nullptr;
    upload->Map(0, nullptr, &mapped);
    std::memcpy(mapped, input.data(), input.size());
    upload->Unmap(0, nullptr);
    const D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{0, {format, kWidth, kHeight, 1, kWidth * 4}};
    D3D12_TEXTURE_COPY_LOCATION texture{}, linear{};
    texture.pResource = source;
    texture.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    linear.pResource = upload;
    linear.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    linear.PlacedFootprint = footprint;
    list->CopyTextureRegion(&texture, 0, 0, 0, &linear, nullptr);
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
    list->SetGraphicsRootSignature(root);
    list->SetDescriptorHeaps(1, &srvHeap);
    list->SetGraphicsRootDescriptorTable(0, srvHeap->GetGPUDescriptorHandleForHeapStart());
    list->SetPipelineState(state);
    float b1[45]{};
    list->SetGraphicsRoot32BitConstants(1, 45, b1, 0);
    const SharpConstants c = Constants(strength, kWidth, kHeight);
    list->SetGraphicsRoot32BitConstants(2, 16, constants ? constants : c.values, 0);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    barrier.Transition.pResource = target;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    texture.pResource = target;
    linear.pResource = readback;
    list->CopyTextureRegion(&linear, 0, 0, 0, &texture, nullptr);
    list->Close();
    ID3D12CommandList* lists[] = {list};
    queue->ExecuteCommandLists(1, lists);
    queue->Signal(fence, 1);
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    fence->SetEventOnCompletion(1, done);
    WaitForSingleObject(done, 10000);
    CloseHandle(done);
    out->resize(input.size());
    readback->Map(0, nullptr, &mapped);
    std::memcpy(out->data(), mapped, out->size());
    readback->Unmap(0, nullptr);
    for (IUnknown* u : std::initializer_list<IUnknown*>{fence, readback, target, upload, source, srvHeap, rtvHeap,
                                                        list, allocator, queue, state, root, device, adapter, factory}) {
        if (u) u->Release();
    }
    return true;
}

int MaxDifference(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    int most = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
        const int d = std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
        most = d > most ? d : most;
    }
    return most;
}

void TestDraw() {
    Check("draw: the build has its DXIL, signed",
          tsv::shaders::HasDxil("xr_blit_sharp") && tsv::shaders::DxilSigned("xr_blit_sharp"));
    const std::vector<uint8_t> input = Input();
    for (const tsv::shaders::Kind kind : {tsv::shaders::Kind::Dxil, tsv::shaders::Kind::Dxbc}) {
        char label[128];
        const char* kindName = tsv::shaders::KindName(kind);
        std::vector<uint8_t> drawn;
        std::snprintf(label, sizeof(label), "draw: %s makes a pipeline and draws", kindName);
        const bool ok = Render("xr_blit_sharp", kind, 1.0f, &drawn);
        Check(label, ok);
        if (!ok) continue;
        const std::vector<uint8_t> want = Expected(input, 1.0f);
        const int diff = MaxDifference(drawn, want);
        std::snprintf(label, sizeof(label), "draw: %s is the CPU's RCAS (most off %d of 255)", kindName, diff);
        std::printf("  %s\n", label);
        Check(label, diff <= 2);
        Check("draw: it sharpened (the edge's dark side darker)",
              drawn[(2 * kWidth + 7) * 4] < input[(2 * kWidth + 7) * 4] &&
                  drawn[(2 * kWidth + 8) * 4] > input[(2 * kWidth + 8) * 4]);
        std::vector<uint8_t> plain;
        std::snprintf(label, sizeof(label), "draw: %s at strength 0 is the image", kindName);
        Check(label, Render("xr_blit_sharp", kind, 0.0f, &plain) && MaxDifference(plain, input) <= 1);
    }
}

// upscale.txt fsr1 (shaders/xr_blit_easu.hlsl): FSR 1's EASU, drawn at the image's own size on
// the software device. EASU's promise: each pixel within the range of the 2x2 texels around its
// position (no ringing), flat stays flat, and the alpha is the image's.
void TestEasu() {
    Check("easu: the words", Parse("fsr1\n").mode == Mode::Fsr1 && Parse("FSR1").understood &&
                                 !Parse("fsr1 2").understood && Parse("fsr1").sharpen == 0.0f);
    Check("easu: fsr is still the game's FSR", Parse("fsr").mode == Mode::Fsr);
    Check("easu: the known words not built", NotBuilt("nis") && NotBuilt("OSR\n") && NotBuilt("anr") &&
                                                  !NotBuilt("fsr1") && !NotBuilt(""));
    const EasuConstants con = Easu(1280, 720, 2560, 1440);
    Check("easu: FsrEasuCon's numbers", Near(con.values[0], 0.5f) && Near(con.values[2], -0.25f) &&
                                            Near(con.values[4], 1.0f / 1280.0f) && Near(con.values[7], -1.0f / 720.0f) &&
                                            Near(con.values[13], 4.0f / 720.0f) && con.values[14] == 0.0f);
    Check("easu: nothing from nothing", Easu(0, 720, 10, 10).values[0] == 0.0f);
    Check("easu: the build has its DXIL, signed",
          tsv::shaders::HasDxil("xr_blit_easu") && tsv::shaders::DxilSigned("xr_blit_easu"));
    const std::vector<uint8_t> input = Input();
    const EasuConstants same = Easu(kWidth, kHeight, kWidth, kHeight);
    for (const tsv::shaders::Kind kind : {tsv::shaders::Kind::Dxil, tsv::shaders::Kind::Dxbc}) {
        char label[128];
        const char* kindName = tsv::shaders::KindName(kind);
        std::vector<uint8_t> drawn;
        std::snprintf(label, sizeof(label), "easu: %s makes a pipeline and draws", kindName);
        const bool ok = Render("xr_blit_easu", kind, 0.0f, &drawn, same.values);
        Check(label, ok);
        if (!ok) continue;
        int outside = 0, flatOff = 0, alphaOff = 0;
        for (UINT y = 0; y < kHeight; ++y) {
            for (UINT x = 0; x < kWidth; ++x) {
                for (int c = 0; c < 3; ++c) {
                    int lo = 255, hi = 0;
                    for (UINT dy = 0; dy < 2; ++dy) {
                        for (UINT dx = 0; dx < 2; ++dx) {
                            const UINT sx = x + dx < kWidth ? x + dx : kWidth - 1;
                            const UINT sy = y + dy < kHeight ? y + dy : kHeight - 1;
                            const int v = input[(sy * kWidth + sx) * 4 + c];
                            lo = v < lo ? v : lo;
                            hi = v > hi ? v : hi;
                        }
                    }
                    const int got = drawn[(y * kWidth + x) * 4 + c];
                    if (got < lo - 1 || got > hi + 1) ++outside;
                    if (lo == hi && std::abs(got - lo) > 1) ++flatOff;
                }
                if (std::abs(drawn[(y * kWidth + x) * 4 + 3] - input[(y * kWidth + x) * 4 + 3]) > 1) ++alphaOff;
            }
        }
        std::snprintf(label, sizeof(label), "easu: %s keeps each pixel in its 2x2 range (%d outside)", kindName, outside);
        Check(label, outside == 0);
        std::snprintf(label, sizeof(label), "easu: %s keeps flat flat (%d off)", kindName, flatOff);
        Check(label, flatOff == 0);
        std::snprintf(label, sizeof(label), "easu: %s keeps the alpha (%d off)", kindName, alphaOff);
        Check(label, alphaOff == 0);
    }
}

}  // namespace

int main() {
    TestParse();
    TestRcas();
    TestAdvice();
    TestFfx();
    TestDraw();
    TestEasu();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
