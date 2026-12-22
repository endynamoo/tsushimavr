// Whole-body slicing on the software device (WARP): a made-up body in the game's vertex layout, cut six times, every
// piece moving on its own, drawn as the game would: ONE draw a part, the input assembler's three interleaved blocks,
// the joints and weights read at SV_VertexID, two palettes (this frame's and the last's) and the game's rule for a
// vertex's row. Checked pixel by pixel: nothing changes at the cut, no piece shows its inside, both eyes, a shadow
// pass, and the motion vectors of every pixel (src/render/SlicePieces.h, src/render/SliceHalve.h).
//   build\bin\slice_pieces_gpu_selftest.exe [a folder for pictures]

#include <windows.h>

#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

#include "render/SliceHalve.h"
#include "slice_test_body.h"

using namespace tsv::slicedraw;
using Microsoft::WRL::ComPtr;

namespace {

int g_checks = 0, g_failures = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}
double Now() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

constexpr UINT kSize = 768;

// Straight code, as the game's shaders are here: four joints written out.
const char kShader[] = R"(
struct Row { float4 r[3]; };
cbuffer C : register(b0) { row_major float4x4 vp; row_major float4x4 lastVp; float4 place; float4 start; };
Buffer<int4> joints : register(t0);
Buffer<float4> weights : register(t1);
StructuredBuffer<Row> now : register(t2);
StructuredBuffer<Row> before : register(t3);
struct In { float3 p : POSITION; float s : TEXCOORD5; float3 n : NORMAL; float3 t : TEXCOORD1; float2 uv : TEXCOORD0; uint id : SV_VertexID; };
struct Out { float4 pos : SV_Position; float3 world : WORLD; float3 n : NORMAL; float4 c : NOWPOS; float4 l : LASTPOS; nointerpolation float row : ROW; };
int RowOf(int j) { return j < -1 ? (int)start.x - 2 - j : j; }
float3 At(StructuredBuffer<Row> b, int row, float4 p) { Row r = b[row]; return float3(dot(r.r[0], p), dot(r.r[1], p), dot(r.r[2], p)); }
Out Vs(In i) {
    Out o;
    int4 j = joints[i.id];
    float3 w = weights[i.id].xyz;
    float w0 = 1.0 - (w.x + w.y + w.z);
    float4 p = float4(i.p * place.w + place.xyz, 1.0);
    float4 n = float4(i.n * 2.0 - 1.0, 0.0);
    int r0 = RowOf(j.x), r1 = RowOf(j.y), r2 = RowOf(j.z), r3 = RowOf(j.w);
    float3 a = At(now, r0, p) * w0 + At(now, r1, p) * w.x + At(now, r2, p) * w.y + At(now, r3, p) * w.z;
    float3 b = At(before, r0, p) * w0 + At(before, r1, p) * w.x + At(before, r2, p) * w.y + At(before, r3, p) * w.z;
    o.n = At(now, r0, n) * w0 + At(now, r1, n) * w.x + At(now, r2, n) * w.y + At(now, r3, n) * w.z;
    o.world = a;
    o.pos = mul(float4(a, 1.0), vp);
    o.c = o.pos;
    o.l = mul(float4(b, 1.0), lastVp);
    o.row = (float)r0;
    return o;
}
struct Px { float4 a : SV_Target0; float4 b : SV_Target1; };
Px Ps(Out i, bool front : SV_IsFrontFace) {
    Px o;
    o.a = float4(i.world, front ? 1.0 : 2.0);
    o.b = float4(i.c.xy / i.c.w - i.l.xy / i.l.w, i.row, normalize(i.n).z);
    return o;
}
)";

struct M4x4 {
    float m[4][4] = {};
};
// A view along `forward` (level) from `eye`: right-handed world with Z up, reverse-Z as the game's.
M4x4 View(const float eye[3], const float f[3], float tan_, bool ortho, float half) {
    const float len = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    const float d[3] = {f[0] / len, f[1] / len, f[2] / len};
    const float up0[3] = {std::fabs(d[2]) > 0.95f ? 1.0f : 0.0f, 0.0f, std::fabs(d[2]) > 0.95f ? 0.0f : 1.0f};
    float r[3] = {d[1] * up0[2] - d[2] * up0[1], d[2] * up0[0] - d[0] * up0[2], d[0] * up0[1] - d[1] * up0[0]};
    const float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    for (float& x : r) x /= rl;
    const float u[3] = {r[1] * d[2] - r[2] * d[1], r[2] * d[0] - r[0] * d[2], r[0] * d[1] - r[1] * d[0]};
    M4x4 o;  // row vectors: clip = p * m
    for (int k = 0; k < 3; ++k) {
        o.m[k][0] = r[k] / (ortho ? half : tan_);
        o.m[k][1] = u[k] / (ortho ? half : tan_);
        o.m[k][2] = ortho ? -d[k] / 1000.0f : 0.0f;
        o.m[k][3] = ortho ? 0.0f : d[k];
    }
    for (int c = 0; c < 4; ++c) {
        for (int k = 0; k < 3; ++k) o.m[3][c] -= eye[k] * o.m[k][c];
    }
    if (ortho) {
        o.m[3][2] += 1.0f;
        o.m[3][3] = 1.0f;
    } else {
        o.m[3][2] = 10.0f;  // near 10 cm, no far
    }
    return o;
}
void Project(const M4x4& v, const float p[3], float out[4]) {
    for (int c = 0; c < 4; ++c) out[c] = p[0] * v.m[0][c] + p[1] * v.m[1][c] + p[2] * v.m[2][c] + v.m[3][c];
}

struct Constants {
    M4x4 vp, lastVp;
    float place[4], start[4];
};

struct Gpu {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> main, shadow;
    ComPtr<ID3D12DescriptorHeap> heap, rtvs, dsvs;
    ComPtr<ID3D12Resource> target[2], depth, shadowMap, back;
    UINT step = 0, used = 0;
    UINT64 value = 0;
    std::vector<ComPtr<ID3D12Resource>> kept;

    ComPtr<ID3D12Resource> Buffer(const void* data, size_t bytes, D3D12_HEAP_TYPE type = D3D12_HEAP_TYPE_UPLOAD) {
        D3D12_HEAP_PROPERTIES h{type};
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = bytes ? bytes : 4;
        d.Height = d.DepthOrArraySize = d.MipLevels = 1;
        d.SampleDesc.Count = 1;
        d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> r;
        device->CreateCommittedResource(&h, D3D12_HEAP_FLAG_NONE, &d,
                                        type == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST,
                                        nullptr, IID_PPV_ARGS(&r));
        if (r && data) {
            void* at = nullptr;
            r->Map(0, nullptr, &at);
            std::memcpy(at, data, bytes);
            r->Unmap(0, nullptr);
        }
        kept.push_back(r);
        return r;
    }
    ComPtr<ID3D12Resource> Texture(DXGI_FORMAT f, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state) {
        D3D12_HEAP_PROPERTIES h{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = d.Height = kSize;
        d.DepthOrArraySize = d.MipLevels = 1;
        d.Format = f;
        d.SampleDesc.Count = 1;
        d.Flags = flags;
        D3D12_CLEAR_VALUE c{f};
        ComPtr<ID3D12Resource> r;
        device->CreateCommittedResource(&h, D3D12_HEAP_FLAG_NONE, &d, state, &c, IID_PPV_ARGS(&r));
        return r;
    }
    bool Make() {
        ComPtr<IDXGIFactory4> factory;
        ComPtr<IDXGIAdapter> warp;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) ||
            FAILED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
            return false;
        }
        D3D12_COMMAND_QUEUE_DESC q{};
        device->CreateCommandQueue(&q, IID_PPV_ARGS(&queue));
        device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator));
        device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list));
        device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 0, 0, 0};
        D3D12_ROOT_PARAMETER p[2] = {};
        p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        p[0].Constants = {0, 0, sizeof(Constants) / 4};
        p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p[1].DescriptorTable = {1, &range};
        D3D12_ROOT_SIGNATURE_DESC rs{2, p, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        ComPtr<ID3DBlob> blob, err, vs, ps;
        D3D12SerializeRootSignature(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
        device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root));
        if (FAILED(D3DCompile(kShader, sizeof(kShader) - 1, "slice", nullptr, nullptr, "Vs", "vs_5_1", 0, 0, &vs, &err)) ||
            FAILED(D3DCompile(kShader, sizeof(kShader) - 1, "slice", nullptr, nullptr, "Ps", "ps_5_1", 0, 0, &ps, &err))) {
            std::printf("%s\n", err ? static_cast<const char*>(err->GetBufferPointer()) : "?");
            return false;
        }
        // The game's own input layout for these streams: the place and its sign, the normal and tangent, the UV.
        const D3D12_INPUT_ELEMENT_DESC in[] = {
            {"POSITION", 0, DXGI_FORMAT_R16G16B16A16_SNORM, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 5, DXGI_FORMAT_R16_SNORM, 0, 6, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R10G10B10A2_UNORM, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 1, DXGI_FORMAT_R10G10B10A2_UNORM, 1, 4, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R16G16_FLOAT, 2, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
        d.pRootSignature = root.Get();
        d.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
        d.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
        d.InputLayout = {in, 5};
        d.SampleMask = ~0u;
        d.BlendState.RenderTarget[0].RenderTargetWriteMask = d.BlendState.RenderTarget[1].RenderTargetWriteMask = 15;
        d.RasterizerState = {D3D12_FILL_MODE_SOLID, D3D12_CULL_MODE_NONE, TRUE};
        d.RasterizerState.DepthClipEnable = TRUE;
        d.DepthStencilState.DepthEnable = TRUE;
        d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        d.NumRenderTargets = 2;
        d.RTVFormats[0] = d.RTVFormats[1] = DXGI_FORMAT_R32G32B32A32_FLOAT;
        d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        d.SampleDesc.Count = 1;
        if (FAILED(device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&main)))) return false;
        d.PS = {};
        d.NumRenderTargets = 0;
        d.RTVFormats[0] = d.RTVFormats[1] = DXGI_FORMAT_UNKNOWN;
        if (FAILED(device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&shadow)))) return false;
        D3D12_DESCRIPTOR_HEAP_DESC h{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 4096, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
        device->CreateDescriptorHeap(&h, IID_PPV_ARGS(&heap));
        h = {D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2};
        device->CreateDescriptorHeap(&h, IID_PPV_ARGS(&rtvs));
        h = {D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 2};
        device->CreateDescriptorHeap(&h, IID_PPV_ARGS(&dsvs));
        step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        for (int k = 0; k < 2; ++k) {
            target[k] = Texture(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
            device->CreateRenderTargetView(target[k].Get(), nullptr, Rtv(k));
        }
        depth = Texture(DXGI_FORMAT_D32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        shadowMap = Texture(DXGI_FORMAT_D32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        device->CreateDepthStencilView(depth.Get(), nullptr, Dsv(0));
        device->CreateDepthStencilView(shadowMap.Get(), nullptr, Dsv(1));
        back = Buffer(nullptr, size_t{kSize} * kSize * 16, D3D12_HEAP_TYPE_READBACK);
        return target[0] && depth && back;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE Rtv(int k) {
        auto h = rtvs->GetCPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<SIZE_T>(k) * device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        return h;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE Dsv(int k) {
        auto h = dsvs->GetCPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<SIZE_T>(k) * device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
        return h;
    }
    void Flush() {
        list->Close();
        ID3D12CommandList* l[] = {list.Get()};
        queue->ExecuteCommandLists(1, l);
        queue->Signal(fence.Get(), ++value);
        if (fence->GetCompletedValue() < value) {
            HANDLE e = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            fence->SetEventOnCompletion(value, e);
            WaitForSingleObject(e, INFINITE);
            CloseHandle(e);
        }
        allocator->Reset();
        list->Reset(allocator.Get(), nullptr);
    }
    std::vector<float> ReadBack(ID3D12Resource* from, D3D12_RESOURCE_STATES state, UINT floats) {
        D3D12_RESOURCE_BARRIER b{};
        b.Transition = {from, 0, state, D3D12_RESOURCE_STATE_COPY_SOURCE};
        list->ResourceBarrier(1, &b);
        D3D12_TEXTURE_COPY_LOCATION to{back.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT}, src{from, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        to.PlacedFootprint.Footprint = {floats == 4 ? DXGI_FORMAT_R32G32B32A32_FLOAT : DXGI_FORMAT_R32_TYPELESS, kSize, kSize, 1, kSize * floats * 4};
        list->CopyTextureRegion(&to, 0, 0, 0, &src, nullptr);
        std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
        list->ResourceBarrier(1, &b);
        Flush();
        std::vector<float> out(size_t{kSize} * kSize * floats);
        void* at = nullptr;
        back->Map(0, nullptr, &at);
        std::memcpy(out.data(), at, out.size() * 4);
        back->Unmap(0, nullptr);
        return out;
    }
};

struct Part {
    D3D12_VERTEX_BUFFER_VIEW vb[3] = {};
    D3D12_INDEX_BUFFER_VIEW ib{};
    ComPtr<ID3D12Resource> joints, weights;
    UINT indices = 0, vertices = 0;
    float place[4] = {};
};
Part Upload(Gpu& g, const RawMesh& m, const std::vector<Block>& blocks, const std::vector<uint16_t>& index, uint32_t vertices) {
    Part p;
    for (int k = 0; k < 3; ++k) {
        const auto r = g.Buffer(blocks[static_cast<size_t>(k)].bytes.data(), blocks[static_cast<size_t>(k)].bytes.size());
        p.vb[k] = {r->GetGPUVirtualAddress(), static_cast<UINT>(blocks[static_cast<size_t>(k)].bytes.size()), blocks[static_cast<size_t>(k)].stride};
    }
    p.joints = g.Buffer(blocks[3].bytes.data(), blocks[3].bytes.size());
    p.weights = g.Buffer(blocks[4].bytes.data(), blocks[4].bytes.size());
    const auto ib = g.Buffer(index.data(), index.size() * 2);
    p.ib = {ib->GetGPUVirtualAddress(), static_cast<UINT>(index.size() * 2), DXGI_FORMAT_R16_UINT};
    p.indices = static_cast<UINT>(index.size());
    p.vertices = vertices;
    std::memcpy(p.place, m.offset, 12);
    p.place[3] = m.scale;
    return p;
}

struct Image {
    std::vector<float> a, b;
    size_t Covered() const {
        size_t n = 0;
        for (size_t i = 3; i < a.size(); i += 4) n += a[i] > 0.0f;
        return n;
    }
};
// All the parts, one draw each, in one view. `shadow`: depth only, into the shadow map.
void Draw(Gpu& g, const std::vector<Part>& parts, const ComPtr<ID3D12Resource>& now, const ComPtr<ID3D12Resource>& last, UINT rows,
          const M4x4& vp, const M4x4& lastVp, bool shadow) {
    ID3D12DescriptorHeap* h[] = {g.heap.Get()};
    g.list->SetDescriptorHeaps(1, h);
    g.list->SetGraphicsRootSignature(g.root.Get());
    g.list->SetPipelineState(shadow ? g.shadow.Get() : g.main.Get());
    g.list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const D3D12_VIEWPORT v{0, 0, static_cast<float>(kSize), static_cast<float>(kSize), 0, 1};
    const D3D12_RECT r{0, 0, kSize, kSize};
    g.list->RSSetViewports(1, &v);
    g.list->RSSetScissorRects(1, &r);
    const auto dsv = g.Dsv(shadow ? 1 : 0);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv[2] = {g.Rtv(0), g.Rtv(1)};
    g.list->OMSetRenderTargets(shadow ? 0 : 2, shadow ? nullptr : rtv, FALSE, &dsv);
    g.list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);
    const float zero[4] = {};
    if (!shadow) {
        g.list->ClearRenderTargetView(rtv[0], zero, 0, nullptr);
        g.list->ClearRenderTargetView(rtv[1], zero, 0, nullptr);
    }
    for (const Part& p : parts) {
        if (!p.indices) continue;
        auto cpu = g.heap->GetCPUDescriptorHandleForHeapStart();
        auto gpu = g.heap->GetGPUDescriptorHandleForHeapStart();
        cpu.ptr += static_cast<SIZE_T>(g.used) * g.step;
        gpu.ptr += static_cast<UINT64>(g.used) * g.step;
        g.used = (g.used + 4) % 4096;
        D3D12_SHADER_RESOURCE_VIEW_DESC d{DXGI_FORMAT_R16G16B16A16_SINT, D3D12_SRV_DIMENSION_BUFFER, D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING};
        d.Buffer.NumElements = p.vertices;
        g.device->CreateShaderResourceView(p.joints.Get(), &d, cpu);
        cpu.ptr += g.step;
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        g.device->CreateShaderResourceView(p.weights.Get(), &d, cpu);
        d.Format = DXGI_FORMAT_UNKNOWN;
        d.Buffer.NumElements = rows;
        d.Buffer.StructureByteStride = kRowBytes;
        cpu.ptr += g.step;
        g.device->CreateShaderResourceView(now.Get(), &d, cpu);
        cpu.ptr += g.step;
        g.device->CreateShaderResourceView(last.Get(), &d, cpu);
        Constants c{vp, lastVp, {p.place[0], p.place[1], p.place[2], p.place[3]}, {9.0f, 0, 0, 0}};
        g.list->SetGraphicsRoot32BitConstants(0, sizeof(c) / 4, &c, 0);
        g.list->SetGraphicsRootDescriptorTable(1, gpu);
        g.list->IASetVertexBuffers(0, 3, p.vb);
        g.list->IASetIndexBuffer(&p.ib);
        g.list->DrawIndexedInstanced(p.indices, 1, 0, 0, 0);
    }
}
Image Take(Gpu& g) {
    Image i;
    i.a = g.ReadBack(g.target[0].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, 4);
    i.b = g.ReadBack(g.target[1].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, 4);
    return i;
}

uint32_t PieceOfRow(const RowTable& t, int row) {
    for (const auto& b : t.blocks()) {
        if (row >= b.base && row < b.base + static_cast<int32_t>(b.joint.size())) return b.piece;
    }
    return 0xFFFFFFFFu;
}

void Picture(const std::string& path, const Image& m, const RowTable& rows) {
    std::vector<uint8_t> px;
    for (size_t i = 0; i < size_t{kSize} * kSize; ++i) {
        const bool on = m.a[i * 4 + 3] > 0.0f;
        const uint32_t id = on ? PieceOfRow(rows, static_cast<int>(m.b[i * 4 + 2])) * 2654435761u : 0;
        const float light = 0.55f + 0.45f * m.b[i * 4 + 3];
        for (int k = 0; k < 3; ++k) {
            px.push_back(on ? static_cast<uint8_t>((90 + ((id >> (8 + 7 * k)) & 127)) * light + 15) : 24);
        }
    }
    if (FILE* f = nullptr; fopen_s(&f, path.c_str(), "wb") == 0 && f) {
        std::fprintf(f, "P6\n%u %u\n255\n", kSize, kSize);
        std::fwrite(px.data(), 1, px.size(), f);
        std::fclose(f);
    }
}

// A piece's own motion: turned about its middle and carried, different each frame.
struct Fling {
    float move[3], turn, middle[3];
};
void Rigid(const Fling& f, float t, float R[3][3], float v[3]) {
    const float c = std::cos(f.turn * t), s = std::sin(f.turn * t);
    const float m[3][3] = {{c, 0, s}, {0, 1, 0}, {-s, 0, c}};
    for (int i = 0; i < 3; ++i) {
        v[i] = f.middle[i] + f.move[i] * t;
        for (int k = 0; k < 3; ++k) {
            R[i][k] = m[i][k];
            v[i] -= m[i][k] * f.middle[k];
        }
    }
}
struct FlingAll {
    std::map<uint32_t, Fling> of;
    float t = 0.0f;
};
bool FlingPose(void* context, uint32_t piece, const uint16_t* joint, int n, const float* his, int, float* out) {
    const auto& all = *static_cast<FlingAll*>(context);
    float R[3][3], v[3];
    Rigid(all.of.at(piece), all.t, R, v);
    for (int q = 0; q < n; ++q) {
        const float* r = his + static_cast<size_t>(joint[q]) * kRowFloats;
        float* o = out + static_cast<size_t>(q) * kRowFloats;
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 4; ++k) o[i * 4 + k] = R[i][0] * r[k] + R[i][1] * r[4 + k] + R[i][2] * r[8 + k] + (k == 3 ? v[i] : 0.0f);
        }
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    Gpu g;
    if (!g.Make()) {
        std::printf("slice_pieces_gpu_selftest: no software device\n");
        return 1;
    }
    std::vector<RawMesh> raw;
    std::vector<Decoded> parts;
    std::vector<CutMesh> cuts;
    const auto source = testbody::Make();
    for (const auto& s : source) {
        RawMesh r;
        const char* why = nullptr;
        if (!testbody::Load(s, &r, &why)) return 1;
        Decoded d;
        Decode(r, testbody::kJoints, &d);
        cuts.push_back(Whole(r, 0));
        raw.push_back(std::move(r));
        parts.push_back(std::move(d));
    }
    int lost = 0;
    Rebind(&parts, &lost);
    std::vector<float> pose;
    const float still[3] = {0, 0, 0};
    testbody::Pose(0.6f, still, &pose);

    const float eyes[2][3] = {{-260, 3.2f, 125}, {-260, -3.2f, 125}}, ahead[3] = {1, 0, -0.08f};
    const M4x4 view[2] = {View(eyes[0], ahead, 0.55f, false, 0), View(eyes[1], ahead, 0.55f, false, 0)};
    const float sun[3] = {-300, 120, 400}, down[3] = {0.6f, -0.25f, -0.76f};
    const M4x4 light = View(sun, down, 0, true, 220.0f);

    const PoseFn his = [](void*, uint32_t, const uint16_t* j, int n, const float* h, int, float* out) {
        for (int k = 0; k < n; ++k) std::memcpy(out + k * kRowFloats, h + j[k] * kRowFloats, kRowBytes);
        return true;
    };
    const auto build = [&](const RowTable& rows, std::vector<Part>* out) {
        out->clear();
        for (size_t i = 0; i < parts.size(); ++i) {
            Packed p;
            const char* why = "";
            const bool ok = Pack(raw[i], parts[i], cuts[i], rows, &p, &why);
            Check("pack", ok);
            if (ok) out->push_back(Upload(g, raw[i], p.blocks, p.index, p.vertices));
        }
    };

    // 1. The parts the game would draw (skin and limbs; the coat's particles are the GPU's), and ours, not cut.
    const auto poseBuffer = g.Buffer(pose.data(), pose.size() * 4);
    std::vector<Part> gameParts;
    for (size_t i = 0; i < 2; ++i) gameParts.push_back(Upload(g, raw[i], raw[i].blocks, raw[i].index, raw[i].vertices));
    Draw(g, gameParts, poseBuffer, poseBuffer, testbody::kJoints, view[0], view[0], false);
    const Image game = Take(g);
    RowTable rows;
    rows.Add(0, JointsOf(0, parts, cuts));
    std::vector<float> now(static_cast<size_t>(rows.end()) * kRowFloats);
    FillRows(rows, his, nullptr, pose.data(), testbody::kJoints, now.data());
    std::vector<Part> ours;
    build(rows, &ours);
    auto nowBuffer = g.Buffer(now.data(), now.size() * 4);
    Draw(g, {ours[0], ours[1]}, nowBuffer, nowBuffer, static_cast<UINT>(rows.end()), view[0], view[0], false);
    const Image same = Take(g);
    size_t differ = 0;
    for (size_t i = 0; i < game.a.size(); i += 4) {
        float d = std::fabs(game.a[i + 3] - same.a[i + 3]);
        for (int k = 0; k < 3; ++k) d = std::fmax(d, std::fabs(game.a[i + k] - same.a[i + k]));
        differ += d > 0.05f;
    }
    Check("not cut: the same picture as the game's own mesh and palette", game.Covered() > 20000 && differ == 0);
    Draw(g, ours, nowBuffer, nowBuffer, static_cast<UINT>(rows.end()), view[0], view[0], false);
    const Image whole = Take(g);

    // 2. Six cuts, each through every piece it crosses.
    std::vector<uint32_t> living = {0};
    std::map<uint32_t, uint32_t> parent;
    uint32_t next = 1;
    for (const auto& c : testbody::kCuts) {
        const auto before = living;
        for (const uint32_t id : before) {
            const HalveReport r = Halve(parts, &cuts, id, next, next + 1, c.point, c.normal, pose.data(), true);
            if (!r.cut()) continue;
            living.erase(std::find(living.begin(), living.end(), id));
            living.push_back(next);
            living.push_back(next + 1);
            parent[next] = parent[next + 1] = id;
            next += 2;
        }
    }
    const RowTable old = rows;
    const std::vector<float> oldRows = now;
    rows.Keep(living);
    for (const uint32_t id : living) rows.Add(id, JointsOf(id, parts, cuts));
    Check("cut: more than seven pieces", living.size() >= 7);
    build(rows, &ours);
    now.assign(static_cast<size_t>(rows.end()) * kRowFloats, 0.0f);
    FillRows(rows, his, nullptr, pose.data(), testbody::kJoints, now.data());
    std::vector<float> last(now.size());
    CarryRows(old, oldRows.data(), rows, [&](uint32_t p) { return parent.count(p) ? parent[p] : 0u; }, last.data());
    nowBuffer = g.Buffer(now.data(), now.size() * 4);
    auto lastBuffer = g.Buffer(last.data(), last.size() * 4);
    Draw(g, ours, nowBuffer, lastBuffer, static_cast<UINT>(rows.end()), view[0], view[0], false);
    const Image cut = Take(g);
    size_t gone = 0, inside = 0, moved = 0;
    for (size_t i = 0; i < cut.a.size(); i += 4) {
        const bool a = whole.a[i + 3] > 0.0f, b = cut.a[i + 3] > 0.0f;
        gone += a != b;
        inside += b && cut.a[i + 3] > 1.5f && whole.a[i + 3] < 1.5f;
        if (a && b) {
            float d = 0.0f;
            for (int k = 0; k < 3; ++k) d = std::fmax(d, std::fabs(whole.a[i + k] - cut.a[i + k]));
            moved += d > 0.6f;
        }
    }
    std::printf("  the cut's frame, nothing moved yet: %zu of %zu pixels appear or go, %zu show an inside, %zu lie elsewhere\n", gone, whole.Covered(), inside, moved);
    Check("cut, not moved: no crack and no inside", gone <= whole.Covered() / 2000 && inside <= whole.Covered() / 2000);
    Check("cut, not moved: the same surface", moved <= whole.Covered() / 500);
    float jump = 0.0f;
    for (size_t i = 0; i < cut.b.size(); i += 4) jump = std::fmax(jump, std::fmax(std::fabs(cut.b[i]), std::fabs(cut.b[i + 1])));
    Check("cut, not moved: no motion vector at the cut's frame", jump < 1.0e-4f);

    // 3. Apart, each on its own way; the frame before is the last palette.
    FlingAll fling;
    int k = 0;
    for (const uint32_t id : living) {
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        for (size_t i = 0; i < parts.size(); ++i) {
            for (const auto& p : cuts[i].pieces) {
                if (p.id != id) continue;
                for (const uint32_t v : p.index) {
                    float q[3];
                    const uint32_t own = parts[i].Vertices();
                    if (v < own) Posed(pose.data(), &parts[i].joint[size_t{4} * v], &parts[i].weight[size_t{4} * v], &parts[i].position[size_t{3} * v], q);
                    else Posed(pose.data(), cuts[i].added[v - own].joint, cuts[i].added[v - own].weight, cuts[i].added[v - own].position, q);
                    for (int x = 0; x < 3; ++x) lo[x] = std::fmin(lo[x], q[x]), hi[x] = std::fmax(hi[x], q[x]);
                }
            }
        }
        Fling f{};
        for (int x = 0; x < 3; ++x) f.middle[x] = 0.5f * (lo[x] + hi[x]);
        f.move[0] = 6.0f * std::sin(static_cast<float>(k) * 2.1f);
        f.move[1] = f.middle[1] * 0.5f + 7.0f * std::sin(static_cast<float>(k) * 1.3f);
        f.move[2] = (f.middle[2] - 100.0f) * 0.55f;
        f.turn = 0.35f * std::sin(static_cast<float>(k) + 1.0f);
        fling.of[id] = f;
        ++k;
    }
    std::vector<float> apart = now, apartLast = now;
    fling.t = 1.0f;
    FillRows(rows, FlingPose, &fling, pose.data(), testbody::kJoints, apart.data());
    fling.t = 0.93f;
    FillRows(rows, FlingPose, &fling, pose.data(), testbody::kJoints, apartLast.data());
    nowBuffer = g.Buffer(apart.data(), apart.size() * 4);
    lastBuffer = g.Buffer(apartLast.data(), apartLast.size() * 4);
    std::set<uint32_t> seen;
    for (int eye = 0; eye < 2; ++eye) {
        Draw(g, ours, nowBuffer, lastBuffer, static_cast<UINT>(rows.end()), view[eye], view[eye], false);
        const Image m = Take(g);
        size_t backs = 0, wrong = 0, lostRows = 0;
        float worst = 0.0f;
        for (size_t i = 0; i < m.a.size(); i += 4) {
            if (!(m.a[i + 3] > 0.0f)) continue;
            backs += m.a[i + 3] > 1.5f;
            const uint32_t id = PieceOfRow(rows, static_cast<int>(m.b[i + 2]));
            if (!fling.of.count(id)) {
                ++lostRows;
                continue;
            }
            seen.insert(id);
            // Where this point of the piece was a frame ago, by the piece's own motion.
            float R[3][3], v[3], R2[3][3], v2[3], at[3], was[3];
            Rigid(fling.of[id], 1.0f, R, v);
            Rigid(fling.of[id], 0.93f, R2, v2);
            for (int x = 0; x < 3; ++x) {
                at[x] = 0.0f;
                for (int y = 0; y < 3; ++y) at[x] += R[y][x] * (m.a[i + y] - v[y]);
            }
            for (int x = 0; x < 3; ++x) was[x] = R2[x][0] * at[0] + R2[x][1] * at[1] + R2[x][2] * at[2] + v2[x];
            float c0[4], c1[4];
            const float w[3] = {m.a[i], m.a[i + 1], m.a[i + 2]};
            Project(view[eye], w, c0);
            Project(view[eye], was, c1);
            const float e = std::fmax(std::fabs(c0[0] / c0[3] - c1[0] / c1[3] - m.b[i]), std::fabs(c0[1] / c0[3] - c1[1] / c1[3] - m.b[i + 1]));
            worst = std::fmax(worst, e);
            wrong += e > 1.0f / kSize;
        }
        std::printf("  eye %d: %zu pixels, %zu show an inside, the motion vectors' worst error %.3f pixels\n", eye, m.Covered(), backs, worst * kSize * 0.5f);
        Check("apart: no piece shows its inside (every cut face is closed)", backs <= m.Covered() / 2000);
        Check("apart: every pixel is a living piece's", lostRows == 0);
        Check("apart: every pixel's motion vector is its own piece's", wrong == 0);
        if (argc > 1) Picture(std::string(argv[1]) + "/pieces_eye" + std::to_string(eye) + ".ppm", m, rows);
    }
    if (argc > 1) Picture(std::string(argv[1]) + "/whole.ppm", cut, rows);
    Check("apart: more than seven pieces in sight", seen.size() >= 7);

    // 4. The shadow pass: the same draws, depth only. Every piece's surface is in the map, where the piece is now.
    Draw(g, ours, nowBuffer, lastBuffer, static_cast<UINT>(rows.end()), light, light, true);
    const auto map = g.ReadBack(g.shadowMap.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, 1);
    size_t tried = 0, missing = 0;
    std::set<uint32_t> cast;
    for (size_t i = 0; i < parts.size(); ++i) {
        const uint32_t own = parts[i].Vertices();
        for (const auto& p : cuts[i].pieces) {
            float R[3][3], v[3];
            Rigid(fling.of[p.id], 1.0f, R, v);
            for (size_t t = 0; t + 2 < p.index.size(); t += 3 * 11) {
                float mid[3] = {};
                for (int c = 0; c < 3; ++c) {
                    const uint32_t x = p.index[t + static_cast<size_t>(c)];
                    float q[3];
                    if (x < own) Posed(pose.data(), &parts[i].joint[size_t{4} * x], &parts[i].weight[size_t{4} * x], &parts[i].position[size_t{3} * x], q);
                    else Posed(pose.data(), cuts[i].added[x - own].joint, cuts[i].added[x - own].weight, cuts[i].added[x - own].position, q);
                    for (int y = 0; y < 3; ++y) mid[y] += q[y] / 3.0f;
                }
                float w[3], c[4];
                for (int y = 0; y < 3; ++y) w[y] = R[y][0] * mid[0] + R[y][1] * mid[1] + R[y][2] * mid[2] + v[y];
                Project(light, w, c);
                const int px = static_cast<int>((c[0] * 0.5f + 0.5f) * kSize), py = static_cast<int>((0.5f - c[1] * 0.5f) * kSize);
                if (px < 1 || py < 1 || px >= static_cast<int>(kSize) - 1 || py >= static_cast<int>(kSize) - 1) continue;
                float nearest = 0.0f;
                for (int a = -1; a <= 1; ++a) {
                    for (int b = -1; b <= 1; ++b) nearest = std::fmax(nearest, map[static_cast<size_t>(py + a) * kSize + static_cast<size_t>(px + b)]);
                }
                ++tried;
                missing += nearest < c[2] - 0.0015f;  // 1.5 cm: reverse, nearer is more
                cast.insert(p.id);
            }
        }
    }
    std::printf("  the shadow map: %zu places tried on %zu pieces, %zu not covered\n", tried, cast.size(), missing);
    Check("shadow: every piece casts its own, where it is", tried > 200 && cast.size() == living.size() && missing == 0);

    // What it costs here: the draws and the triangles; the software device's time only as a ratio.
    size_t before = 0, after = 0;
    for (const auto& r : raw) before += r.index.size() / 3;
    for (const auto& p : ours) after += p.indices / 3;
    double t[2] = {};
    for (int round = 0; round < 12; ++round) {
        Draw(g, gameParts, poseBuffer, poseBuffer, testbody::kJoints, view[0], view[0], false);
        double s = Now();
        g.Flush();
        if (round > 1) t[0] += Now() - s;
        Draw(g, {ours[0], ours[1]}, nowBuffer, lastBuffer, static_cast<UINT>(rows.end()), view[0], view[0], false);
        s = Now();
        g.Flush();
        if (round > 1) t[1] += Now() - s;
    }
    std::printf("  %zu pieces: %zu draws before, %zu after; %zu triangles before, %zu after; the software device takes x%.2f\n", living.size(), raw.size(),
                ours.size(), before, after, t[0] > 0.0 ? t[1] / t[0] : 0.0);
    Check("cost: no more draws than before", ours.size() == raw.size());

    std::printf("slice_pieces_gpu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
