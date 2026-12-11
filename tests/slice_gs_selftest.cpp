// Offline checks for mesh slicing's stage 1 on the software device (WARP): the GS written from a
// VS's output signature links to that VS (its input signature matches the VS's outputs, both
// compilers), the cut's root constants append to a root signature, a captured pipeline plus the
// GS makes a variant, and drawn with the clip-space plane it keeps only what is below the plane
// (src/render/SliceCut.h, src/render/SliceVariant.cpp; docs/MESH-SLICING.md "Stage 1").
//
//   build\bin\slice_gs_selftest.exe

#include <windows.h>

#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxcapi.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "render/SliceCut.h"
#include "render/SliceVariant.h"

using namespace tsv::slice;
namespace variant = tsv::slicevariant;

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

std::vector<uint8_t> Fxc(const char* source, const char* entry, const char* target) {
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    std::vector<uint8_t> out;
    if (SUCCEEDED(D3DCompile(source, std::strlen(source), "test", nullptr, nullptr, entry, target,
                             D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)) &&
        code) {
        const auto* p = static_cast<const uint8_t*>(code->GetBufferPointer());
        out.assign(p, p + code->GetBufferSize());
    } else if (errors) {
        std::printf("  fxc %s: %s\n", entry, static_cast<const char*>(errors->GetBufferPointer()));
    }
    if (code) code->Release();
    if (errors) errors->Release();
    return out;
}

// The SDK's dxcompiler.dll (the build's own dxc), for the DXIL half; empty when it is not there.
std::wstring DxcDir() {
#ifdef TSV_DXC_DIR
    return std::wstring(TSV_DXC_DIR);
#else
    return std::wstring();
#endif
}

std::vector<uint8_t> Dxc(const char* source, const wchar_t* entry, const wchar_t* target) {
    static DxcCreateInstanceProc create = nullptr;
    static bool tried = false;
    std::vector<uint8_t> out;
    if (!tried) {
        tried = true;
        const std::wstring dir = DxcDir();
        if (!dir.empty()) {
            LoadLibraryW((dir + L"\\dxil.dll").c_str());
            if (HMODULE m = LoadLibraryW((dir + L"\\dxcompiler.dll").c_str())) {
                create = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(m, "DxcCreateInstance"));
            }
        }
    }
    if (!create) return out;
    IDxcCompiler3* compiler = nullptr;
    if (FAILED(create(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler))) || !compiler) return out;
    DxcBuffer buffer{source, std::strlen(source), DXC_CP_UTF8};
    LPCWSTR args[] = {L"-T", target, L"-E", entry, L"-O3"};
    IDxcResult* result = nullptr;
    if (SUCCEEDED(compiler->Compile(&buffer, args, 5, nullptr, IID_PPV_ARGS(&result))) && result) {
        HRESULT status = E_FAIL;
        result->GetStatus(&status);
        IDxcBlob* object = nullptr;
        if (SUCCEEDED(status) &&
            SUCCEEDED(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr)) && object) {
            const auto* p = static_cast<const uint8_t*>(object->GetBufferPointer());
            out.assign(p, p + object->GetBufferSize());
            object->Release();
        }
        result->Release();
    }
    compiler->Release();
    return out;
}

// The signature part `fourcc` of a container.
bool Signature(const std::vector<uint8_t>& code, const char* fourcc, ShaderInfo* out) {
    *out = ShaderInfo{};
    bool found = false;
    ForEachPart(code.data(), code.size(), [&](const uint8_t* head, const uint8_t* p, uint32_t size) {
        if (!found && std::memcmp(head, fourcc, 4) == 0) {
            ParseSignature(reinterpret_cast<const char*>(head), p, size, out);
            found = true;
        }
    });
    return found;
}

// Every VS output has a GS input of the same name, index, register and mask.
bool Links(const ShaderInfo& vs, const ShaderInfo& gsIn) {
    if (vs.outputs != gsIn.outputs) {
        std::printf("  VS %d outputs, GS %d inputs\n", vs.outputs, gsIn.outputs);
        return false;
    }
    for (int i = 0; i < vs.outputs; ++i) {
        const SigElement& a = vs.out[i];
        bool met = false;
        for (int j = 0; j < gsIn.outputs && !met; ++j) {
            const SigElement& b = gsIn.out[j];
            met = std::strcmp(a.name, b.name) == 0 && a.index == b.index && a.reg == b.reg &&
                  a.mask == b.mask && a.componentType == b.componentType;
        }
        if (!met) {
            std::printf("  %s%u r%u mask 0x%X has no GS input to match\n", a.name, a.index, a.reg, a.mask);
            return false;
        }
    }
    return true;
}

// Outputs packed the way a game's VS might: shared registers, integers, the position not first.
const char* kVsPacked = R"(
cbuffer View : register(b0) { row_major float4x4 g_vp; };
struct VOut {
    float3 world : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float2 uv2 : TEXCOORD2;
    nointerpolation uint id : TEXCOORD3;
    float4 pos : SV_Position;
    float4 color : COLOR0;
    float  fog : FOG;
};
VOut main(float3 p : POSITION, uint v : SV_VertexID) {
    VOut o;
    o.world = p;
    o.uv = p.xz * 0.01;
    o.uv2 = p.zx;
    o.id = v;
    o.pos = mul(float4(p, 1.0), g_vp);
    o.color = float4(1, 0, 0, 1);
    o.fog = p.y;
    return o;
}
)";

const char* kPsPacked = R"(
struct VOut {
    float3 world : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float2 uv2 : TEXCOORD2;
    nointerpolation uint id : TEXCOORD3;
    float4 pos : SV_Position;
    float4 color : COLOR0;
    float  fog : FOG;
};
float4 main(VOut i) : SV_Target { return float4(i.color.rgb, 1.0) + 0.0 * float4(i.uv, i.uv2) * i.fog; }
)";

void TestSignatures(const char* label, const std::vector<uint8_t>& vs, bool dxil) {
    ShaderInfo info;
    const bool parsed = ParseShader(vs.data(), vs.size(), &info);
    Check("gs: the VS parses", parsed && info.programType == 1 && info.outputs >= 7);
    Check("gs: the VS can take the GS", GsRefusal(info) == nullptr);
    if (GsRefusal(info)) std::printf("  %s: %s\n", label, GsRefusal(info));
    for (int linkTest = 0; linkTest < 2; ++linkTest) {
        std::vector<uint8_t> gs;
        std::string why;
        const bool made = variant::CompileGs(info, linkTest != 0, dxil ? DxcDir() : std::wstring(), &gs, &why);
        Check(dxil ? "gs: dxc compiles the GS" : "gs: fxc compiles the GS", made);
        if (!made) {
            std::printf("  %s: %s\n%s\n", label, why.c_str(), GsSource(info, linkTest != 0).c_str());
            continue;
        }
        ShaderInfo gsIn;
        const bool hasIn = Signature(gs, dxil ? "ISG1" : "ISGN", &gsIn);
        Check("gs: its input signature is there", hasIn);
        Check("gs: its inputs are the VS's outputs, register for register", hasIn && Links(info, gsIn));
        ShaderInfo gsOut;
        ParseShader(gs.data(), gs.size(), &gsOut);
        bool clip = false;
        for (int i = 0; i < gsOut.outputs; ++i) clip = clip || gsOut.out[i].systemValue == 2;
        Check("gs: it writes SV_ClipDistance", clip && gsOut.programType == 2);
    }
}

// ---------------------------------------------------------------- the draw

constexpr UINT kSize = 128;

// A camera at (0, 0, 100) looking along +Y (Z up), the game's row-vector convention.
void ViewProj(float out[16]) {
    const float s = 2.5f;  // 1 / tan(half the view)
    // View: x_v = x, y_v = z - 100, z_v = y. Projection: w = z_v, depth 0..1 over 10..10000.
    const float n = 10.0f, f = 10000.0f;
    const float a = f / (f - n), b = -n * f / (f - n);
    const float V[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, -100, 0, 1};
    const float P[16] = {s, 0, 0, 0, 0, s, 0, 0, 0, 0, a, 1, 0, 0, b, 0};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) sum += V[r * 4 + k] * P[k * 4 + c];
            out[r * 4 + c] = sum;
        }
    }
}

struct Device {
    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Resource* vertices = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 fenceValue = 0;
};

bool Open(Device* d) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d->device)))) {
        return false;
    }
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, back{D3D12_HEAP_TYPE_READBACK},
        upload{D3D12_HEAP_TYPE_UPLOAD};
    D3D12_RESOURCE_DESC image{};
    image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    image.Width = kSize;
    image.Height = kSize;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    image.SampleDesc = {1, 0};
    image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{DXGI_FORMAT_R8G8B8A8_UNORM, {1.0f, 1.0f, 1.0f, 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kSize) * 4 * kSize;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_RESOURCE_DESC vb = buffer;
    vb.Width = 4096;
    if (FAILED(d->device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&d->queue))) ||
        FAILED(d->device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&d->allocator))) ||
        FAILED(d->device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, d->allocator, nullptr,
                                            IID_PPV_ARGS(&d->list))) ||
        FAILED(d->device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&d->heap))) ||
        FAILED(d->device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image,
                                                  D3D12_RESOURCE_STATE_RENDER_TARGET, &clear,
                                                  IID_PPV_ARGS(&d->target))) ||
        FAILED(d->device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer,
                                                  D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                  IID_PPV_ARGS(&d->readback))) ||
        FAILED(d->device->CreateCommittedResource(&upload, D3D12_HEAP_FLAG_NONE, &vb,
                                                  D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                  IID_PPV_ARGS(&d->vertices))) ||
        FAILED(d->device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&d->fence)))) {
        return false;
    }
    d->device->CreateRenderTargetView(d->target, nullptr, d->heap->GetCPUDescriptorHandleForHeapStart());
    // A wall 500 cm ahead: x -100..100, z 0..200 (y 500), two triangles.
    const float wall[6][3] = {{-100, 500, 0},   {-100, 500, 200}, {100, 500, 200},
                              {-100, 500, 0},   {100, 500, 200},  {100, 500, 0}};
    void* p = nullptr;
    if (FAILED(d->vertices->Map(0, nullptr, &p))) return false;
    std::memcpy(p, wall, sizeof(wall));
    d->vertices->Unmap(0, nullptr);
    return d->list->Close() == S_OK;
}

// Draws the wall with `pso` (and `plane` in the cut's root constants when `param` >= 0), reads
// the image back.
bool Draw(Device* d, ID3D12RootSignature* root, ID3D12PipelineState* pso, int param,
          const float plane[4], std::vector<uint8_t>* out) {
    if (FAILED(d->allocator->Reset()) || FAILED(d->list->Reset(d->allocator, pso))) return false;
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = d->heap->GetCPUDescriptorHandleForHeapStart();
    const float white[4] = {1, 1, 1, 1};
    const D3D12_VIEWPORT viewport{0, 0, kSize, kSize, 0, 1};
    const D3D12_RECT scissor{0, 0, kSize, kSize};
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = d->target;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    if (d->fenceValue) d->list->ResourceBarrier(1, &barrier);
    d->list->ClearRenderTargetView(rtv, white, 0, nullptr);
    d->list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    d->list->RSSetViewports(1, &viewport);
    d->list->RSSetScissorRects(1, &scissor);
    d->list->SetGraphicsRootSignature(root);
    float vp[16];
    ViewProj(vp);
    d->list->SetGraphicsRoot32BitConstants(0, 16, vp, 0);
    if (param >= 0) d->list->SetGraphicsRoot32BitConstants(static_cast<UINT>(param), 4, plane, 0);
    D3D12_VERTEX_BUFFER_VIEW view{d->vertices->GetGPUVirtualAddress(), 6 * 12, 12};
    d->list->IASetVertexBuffers(0, 1, &view);
    d->list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    d->list->DrawInstanced(6, 1, 0, 0);
    std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
    d->list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = d->readback;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, kSize, kSize, 1, kSize * 4};
    from.pResource = d->target;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    d->list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    if (FAILED(d->list->Close())) return false;
    ID3D12CommandList* lists[] = {d->list};
    d->queue->ExecuteCommandLists(1, lists);
    ++d->fenceValue;
    if (FAILED(d->queue->Signal(d->fence, d->fenceValue)) ||
        FAILED(d->fence->SetEventOnCompletion(d->fenceValue, nullptr)) ||
        FAILED(d->device->GetDeviceRemovedReason())) {
        return false;
    }
    void* data = nullptr;
    if (FAILED(d->readback->Map(0, nullptr, &data))) return false;
    out->assign(static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + kSize * kSize * 4);
    d->readback->Unmap(0, nullptr);
    return true;
}

bool Red(const std::vector<uint8_t>& image, UINT x, UINT y) {
    const uint8_t* p = &image[(y * kSize + x) * 4];
    return p[0] > 200 && p[1] < 50 && p[2] < 50;
}

bool White(const std::vector<uint8_t>& image, UINT x, UINT y) {
    const uint8_t* p = &image[(y * kSize + x) * 4];
    return p[0] > 200 && p[1] > 200 && p[2] > 200;
}

// The pixel row of world height z on the wall (500 cm ahead).
UINT RowOf(float z) {
    const float ndc = (z - 100.0f) * 2.5f / 500.0f;
    return static_cast<UINT>((1.0f - ndc) * 0.5f * kSize);
}

void TestDraw(D3D_ROOT_SIGNATURE_VERSION version, bool dxil) {
    Device d;
    if (!Open(&d)) {
        Check("draw: the software device", false);
        return;
    }
    const std::vector<uint8_t> vs = dxil ? Dxc(kVsPacked, L"main", L"vs_6_0") : Fxc(kVsPacked, "main", "vs_5_1");
    const std::vector<uint8_t> ps = dxil ? Dxc(kPsPacked, L"main", L"ps_6_0") : Fxc(kPsPacked, "main", "ps_5_1");
    Check("draw: the test's VS and PS compile", !vs.empty() && !ps.empty());
    if (vs.empty() || ps.empty()) return;

    // The game's root signature: the VS's view (16 constants) and a CBV it does not use.
    ID3DBlob* blob = nullptr;
    if (version == D3D_ROOT_SIGNATURE_VERSION_1_0) {
        D3D12_ROOT_PARAMETER params[2] = {};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = 16;
        params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[1].Descriptor.ShaderRegister = 1;
        params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC desc{2, params, 0, nullptr,
                                       D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT |
                                           D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS};
        D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1_0, &blob, nullptr);
    } else {
        D3D12_ROOT_PARAMETER1 params[2] = {};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = 16;
        params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[1].Descriptor.ShaderRegister = 1;
        params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_VERSIONED_ROOT_SIGNATURE_DESC desc{};
        desc.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
        desc.Desc_1_1 = {2, params, 0, nullptr,
                         D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT |
                             D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS};
        D3D12SerializeVersionedRootSignature(&desc, &blob, nullptr);
    }
    Check("root: the game's serializes", blob != nullptr);
    if (!blob) return;
    RootSigInfo info;
    Check("root: the probe's parser reads it",
          ParseRootSignature(static_cast<const uint8_t*>(blob->GetBufferPointer()), blob->GetBufferSize(), &info) &&
              info.params == 2 && info.dwords == 18 && (info.flags & kFlagDenyGs));
    ID3DBlob* cut = nullptr;
    uint32_t param = 0;
    std::string why;
    const bool appended =
        variant::AppendCutConstants(blob->GetBufferPointer(), blob->GetBufferSize(), info, &cut, &param, &why);
    Check("root: the cut's constants append", appended && cut && param == 2);
    if (!appended) {
        std::printf("  %s\n", why.c_str());
        return;
    }
    RootSigInfo after;
    Check("root: appended last, 4 DWORDs more, the GS allowed",
          ParseRootSignature(static_cast<const uint8_t*>(cut->GetBufferPointer()), cut->GetBufferSize(), &after) &&
              after.params == 3 && after.dwords == 22 && !(after.flags & kFlagDenyGs) &&
              after.version == info.version);
    // Twice: its space is taken now.
    ID3DBlob* again = nullptr;
    uint32_t param2 = 0;
    Check("root: not appended twice (its space taken)",
          !variant::AppendCutConstants(cut->GetBufferPointer(), cut->GetBufferSize(), after, &again, &param2, &why) &&
              !again);
    ID3D12RootSignature* root = nullptr;
    Check("root: the device takes it",
          SUCCEEDED(d.device->CreateRootSignature(0, cut->GetBufferPointer(), cut->GetBufferSize(),
                                                  IID_PPV_ARGS(&root))) && root);
    if (!root) return;

    // The game's pipeline, as the hook sees it, captured.
    D3D12_INPUT_ELEMENT_DESC element{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
                                     D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = root;
    desc.VS = {vs.data(), vs.size()};
    desc.PS = {ps.data(), ps.size()};
    desc.SampleMask = UINT_MAX;
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.RasterizerState.DepthClipEnable = TRUE;
    desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    desc.InputLayout = {&element, 1};
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc = {1, 0};
    ID3D12PipelineState* game = nullptr;
    Check("draw: the game's pipeline", SUCCEEDED(d.device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&game))));
    const char* refused = "";
    const variant::Captured* captured = variant::CaptureGraphics(desc, &refused);
    Check("capture: taken", captured != nullptr);
    if (!captured || !game) {
        std::printf("  capture: %s\n", refused);
        return;
    }
    {
        // A stream of the same pipeline is captured the same way.
        struct alignas(void*) RootSub { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t; ID3D12RootSignature* v; };
        struct alignas(void*) CodeSub { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t; D3D12_SHADER_BYTECODE v; };
        struct alignas(void*) LayoutSub { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t; D3D12_INPUT_LAYOUT_DESC v; };
        struct alignas(void*) TopoSub { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t; D3D12_PRIMITIVE_TOPOLOGY_TYPE v; };
        struct alignas(void*) RtSub { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t; D3D12_RT_FORMAT_ARRAY v; };
        struct Stream {
            RootSub root;
            CodeSub vs;
            CodeSub ps;
            LayoutSub layout;
            TopoSub topology;
            RtSub targets;
        } stream{{D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE, root},
                 {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS, desc.VS},
                 {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS, desc.PS},
                 {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT, desc.InputLayout},
                 {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY, D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE},
                 {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS, {{DXGI_FORMAT_R8G8B8A8_UNORM}, 1}}};
        const D3D12_PIPELINE_STATE_STREAM_DESC sd{sizeof(stream), &stream};
        const variant::Captured* fromStream = variant::CaptureStream(sd, &refused);
        Check("capture: from a pipeline stream", fromStream != nullptr);
        if (!fromStream) std::printf("  stream: %s\n", refused);
        variant::Release(fromStream);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC lines = desc;
        lines.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
        Check("capture: lines refused", variant::CaptureGraphics(lines, &refused) == nullptr &&
                                            std::strcmp(refused, "not triangles") == 0);
    }
    std::vector<uint8_t> gs, gsLink;
    Check("variant: the GS compiles from the captured VS",
          variant::CompileGs(variant::VsOf(*captured), false, dxil ? DxcDir() : std::wstring(), &gs, &why));
    if (gs.empty()) std::printf("  %s\n", why.c_str());
    variant::CompileGs(variant::VsOf(*captured), true, dxil ? DxcDir() : std::wstring(), &gsLink, &why);
    ID3D12PipelineState* cutPso = nullptr;
    ID3D12PipelineState* linkPso = nullptr;
    Check("variant: built", variant::BuildVariant(d.device, *captured, gs, &cutPso, &why) && cutPso);
    if (!cutPso) std::printf("  %s\n", why.c_str());
    Check("variant: the link test builds", variant::BuildVariant(d.device, *captured, gsLink, &linkPso, &why) && linkPso);
    if (!cutPso || !linkPso) return;

    float vp[16];
    ViewProj(vp);
    const UINT mid = kSize / 2;
    const UINT above = RowOf(170.0f), below = RowOf(60.0f), cutRow = RowOf(120.0f);
    std::vector<uint8_t> image;
    const float none[4] = {};
    Check("draw: the game's pipeline draws the whole wall",
          Draw(&d, root, game, -1, none, &image) && Red(image, mid, above) && Red(image, mid, below) &&
              White(image, 2, 2));
    Check("draw: the link test draws it whole too",
          Draw(&d, root, linkPso, -1, none, &image) && Red(image, mid, above) && Red(image, mid, below));

    // `fixed`: a level plane 120 cm up. Above it is gone, below stays.
    float clip[4];
    Check("draw: the clip-space plane", ClipPlane(vp, Level(120.0f), clip));
    Check("draw: a level cut keeps only the lower part",
          Draw(&d, root, cutPso, static_cast<int>(param), clip, &image) && White(image, mid, above) &&
              Red(image, mid, below) && White(image, mid, cutRow - 3) && Red(image, mid, cutRow + 3));
    // A diagonal cut from the blade: the left side higher than the right.
    const float at[3] = {0, 500, 100}, blade[3] = {100, 0, -50}, move[3] = {0, 1, 0};  // a swing into the wall
    const Plane slant = FromBlade(at, blade, move);
    Check("draw: a slanted plane from the blade", slant.valid && ClipPlane(vp, slant, clip));
    // At x = -80 the plane is at z = 140; at x = +80, z = 60.
    const UINT left = static_cast<UINT>((1.0f + (-80.0f * 2.5f / 500.0f)) * 0.5f * kSize);
    const UINT right = static_cast<UINT>((1.0f + (80.0f * 2.5f / 500.0f)) * 0.5f * kSize);
    Check("draw: the slanted cut follows the blade",
          Draw(&d, root, cutPso, static_cast<int>(param), clip, &image) && Red(image, left, RowOf(120.0f)) &&
              White(image, left, RowOf(160.0f)) && White(image, right, RowOf(80.0f)) &&
              Red(image, right, RowOf(40.0f)));
    variant::Release(captured);
}

}  // namespace

int main() {
    {
        const std::vector<uint8_t> vs = Fxc(kVsPacked, "main", "vs_5_1");
        Check("fxc: the packed VS compiles", !vs.empty());
        if (!vs.empty()) TestSignatures("DXBC", vs, false);
    }
    TestDraw(D3D_ROOT_SIGNATURE_VERSION_1_0, false);
    TestDraw(D3D_ROOT_SIGNATURE_VERSION_1_1, false);
    const std::vector<uint8_t> vsDxil = Dxc(kVsPacked, L"main", L"vs_6_0");
    if (vsDxil.empty()) {
        std::printf("slice_gs: no dxcompiler.dll in the SDK: the DXIL half is skipped\n");
    } else {
        TestSignatures("DXIL", vsDxil, true);
        TestDraw(D3D_ROOT_SIGNATURE_VERSION_1_1, true);
    }
    std::printf("slice_gs: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
