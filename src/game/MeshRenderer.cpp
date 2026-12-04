// Minimal static OBJ renderer for the VR body proxy. Loads Jin's actual body
// mesh, draws it as flat-shaded triangles in front of the view.

#include "game/MeshRenderer.h"

#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>
#include <cmath>

#include "common/Log.h"

namespace tsv::mesh {
namespace {

struct Vertex {
    float position[3];
    float normal[3];
};

std::vector<Vertex> g_vertices;
ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;
ID3D12Resource* g_vertexBuffer = nullptr;
D3D12_VERTEX_BUFFER_VIEW g_vertexView{};
uint32_t g_vertexCount = 0;
DirectX::XMFLOAT3 g_firstVertex{};
bool g_ready = false;

bool CompileShaders(ID3DBlob** vs, ID3DBlob** ps) {
    static const char* shader = R"(
cbuffer Mesh : register(b0) {
    float4 tint;
};
struct VSIn {
    float3 position : POSITION;
    float3 normal : NORMAL;
};
struct VSOut {
    float4 position : SV_Position;
    float3 normal : NORMAL;
};
VSOut VSMain(VSIn input) {
    VSOut output;
    output.position = float4(input.position, 1.0);
    output.normal = input.normal;
    return output;
}
float4 PSMain(VSOut input) : SV_Target {
    float3 n = normalize(input.normal);
    float light = saturate(dot(n, normalize(float3(0.35, 0.8, -0.45))));
    float3 color = tint.rgb * (0.35 + 0.65 * light);
    return float4(color, 1.0);
}
)";
    ID3DBlob* error = nullptr;
    HRESULT hr = D3DCompile(shader, std::strlen(shader), "mesh", nullptr, nullptr, "VSMain",
                            "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, vs, &error);
    if (FAILED(hr)) {
        Log("mesh: VS compile failed: %s", error ? static_cast<const char*>(error->GetBufferPointer()) : "?");
        if (error) error->Release();
        return false;
    }
    hr = D3DCompile(shader, std::strlen(shader), "mesh", nullptr, nullptr, "PSMain", "ps_5_0",
                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, ps, &error);
    if (FAILED(hr)) {
        Log("mesh: PS compile failed: %s", error ? static_cast<const char*>(error->GetBufferPointer()) : "?");
        if (error) error->Release();
        (*vs)->Release();
        return false;
    }
    if (error) error->Release();
    return true;
}

bool LoadObj(const std::wstring& path, std::vector<Vertex>& vertices) {
    std::ifstream file(path);
    if (!file) {
        Log("mesh: OBJ not found");
        return false;
    }
    std::vector<DirectX::XMFLOAT3> positions;
    std::string line;
    DirectX::XMFLOAT3 minP{1e9f, 1e9f, 1e9f};
    DirectX::XMFLOAT3 maxP{-1e9f, -1e9f, -1e9f};
    while (std::getline(file, line)) {
        if (line.rfind("v ", 0) == 0) {
            std::istringstream stream(line.substr(2));
            DirectX::XMFLOAT3 p{};
            stream >> p.x >> p.y >> p.z;
            positions.push_back(p);
            minP.x = std::min(minP.x, p.x); minP.y = std::min(minP.y, p.y); minP.z = std::min(minP.z, p.z);
            maxP.x = std::max(maxP.x, p.x); maxP.y = std::max(maxP.y, p.y); maxP.z = std::max(maxP.z, p.z);
        } else if (line.rfind("f ", 0) == 0) {
            std::istringstream stream(line.substr(2));
            std::vector<int> indices;
            std::string token;
            while (stream >> token) {
                const size_t slash = token.find('/');
                const int index = std::atoi((slash == std::string::npos ? token : token.substr(0, slash)).c_str());
                if (index > 0 && static_cast<size_t>(index) <= positions.size()) {
                    indices.push_back(index - 1);
                }
            }
            for (size_t i = 1; i + 1 < indices.size(); ++i) {
                const auto point = [](const DirectX::XMFLOAT3& p) {
                    // Blender OBJ: X depth, Y lateral, Z height (0..151 cm).
                    // Convert to X lateral, Y up, Z depth, centered on the body.
                    return DirectX::XMFLOAT3{p.y, p.z - 75.0f, p.x - 1.5f};
                };
                const DirectX::XMFLOAT3 a = point(positions[indices[0]]);
                const DirectX::XMFLOAT3 b = point(positions[indices[i]]);
                const DirectX::XMFLOAT3 c = point(positions[indices[i + 1]]);
                const DirectX::XMVECTOR va = DirectX::XMLoadFloat3(&a);
                const DirectX::XMVECTOR vb = DirectX::XMLoadFloat3(&b);
                const DirectX::XMVECTOR vc = DirectX::XMLoadFloat3(&c);
                DirectX::XMVECTOR normal = DirectX::XMVector3Normalize(
                    DirectX::XMVector3Cross(DirectX::XMVectorSubtract(vb, va),
                                            DirectX::XMVectorSubtract(vc, va)));
                DirectX::XMFLOAT3 n{};
                DirectX::XMStoreFloat3(&n, normal);
                for (const DirectX::XMFLOAT3* p : {&a, &b, &c}) {
                    Vertex vertex{};
                    vertex.position[0] = p->x;
                    vertex.position[1] = p->y;
                    vertex.position[2] = p->z;
                    vertex.normal[0] = n.x;
                    vertex.normal[1] = n.y;
                    vertex.normal[2] = n.z;
                    vertices.push_back(vertex);
                }
            }
        }
    }
    return !vertices.empty();
}

}  // namespace

bool Initialize(ID3D12Device* device, DXGI_FORMAT rtvFormat, const std::wstring& directory) {
    if (!device || g_ready) {
        return g_ready;
    }
    // Once: jin_body.obj is a development file (a player has none), and asking for it every
    // image logged "OBJ not found" thousands of times a minute.
    static bool tried = false;
    if (tried) {
        return false;
    }
    tried = true;
    std::vector<Vertex> vertices;
    if (!LoadObj(directory + L"jin_body.obj", vertices)) {
        return false;
    }
    g_vertexCount = static_cast<uint32_t>(vertices.size());
    g_vertices = vertices;
    g_firstVertex = DirectX::XMFLOAT3{vertices[0].position[0], vertices[0].position[1],
                                      vertices[0].position[2]};

    const UINT bufferSize = static_cast<UINT>(vertices.size() * sizeof(Vertex));
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bufferSize;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_UNKNOWN;
    desc.SampleDesc = {1, 0};
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                               D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                               IID_PPV_ARGS(&g_vertexBuffer)))) {
        Log("mesh: vertex buffer creation failed");
        return false;
    }
    void* mapped = nullptr;
    if (FAILED(g_vertexBuffer->Map(0, nullptr, &mapped))) {
        Log("mesh: vertex buffer map failed");
        return false;
    }
    std::memcpy(mapped, vertices.data(), bufferSize);
    g_vertexBuffer->Unmap(0, nullptr);
    g_vertexView.BufferLocation = g_vertexBuffer->GetGPUVirtualAddress();
    g_vertexView.SizeInBytes = bufferSize;
    g_vertexView.StrideInBytes = sizeof(Vertex);

    D3D12_ROOT_PARAMETER parameter{};
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter.Constants.ShaderRegister = 0;
    parameter.Constants.Num32BitValues = 4;
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 1;
    rootDesc.pParameters = &parameter;
    rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ID3DBlob* serialized = nullptr;
    ID3DBlob* error = nullptr;
    if (FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1,
                                           &serialized, &error))) {
        Log("mesh: root signature serialize failed");
        if (error) error->Release();
        return false;
    }
    if (FAILED(device->CreateRootSignature(0, serialized->GetBufferPointer(),
                                           serialized->GetBufferSize(),
                                           IID_PPV_ARGS(&g_root)))) {
        Log("mesh: root signature creation failed");
        serialized->Release();
        return false;
    }
    serialized->Release();

    ID3DBlob* vs = nullptr;
    ID3DBlob* ps = nullptr;
    if (!CompileShaders(&vs, &ps)) {
        return false;
    }
    D3D12_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pso.InputLayout = {layout, 2};
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.RTVFormats[0] = rtvFormat;
    pso.NumRenderTargets = 1;
    pso.SampleDesc = {1, 0};
    pso.SampleMask = 0xFFFFFFFF;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.FrontCounterClockwise = FALSE;
    pso.DepthStencilState.DepthEnable = FALSE;
    pso.DepthStencilState.StencilEnable = FALSE;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    vs->Release();
    ps->Release();
    const HRESULT psoResult = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&g_pso));
    if (FAILED(psoResult)) {
        Log("mesh: PSO creation failed (0x%08X)", static_cast<unsigned>(psoResult));
        ID3D12InfoQueue* info = nullptr;
        if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&info))) && info) {
            const UINT64 count = info->GetNumStoredMessages();
            for (UINT64 i = 0; i < count; ++i) {
                SIZE_T size = 0;
                info->GetMessage(i, nullptr, &size);
                if (size == 0) continue;
                std::vector<char> buffer(size);
                auto* message = reinterpret_cast<D3D12_MESSAGE*>(buffer.data());
                if (SUCCEEDED(info->GetMessage(i, message, &size))) {
                    Log("mesh: debug: %s", message->pDescription);
                }
            }
            info->Release();
        }
        return false;
    }
    g_ready = true;
    Log("mesh: Jin body loaded (%u triangles)", g_vertexCount / 3);
    return true;
}

void Draw(ID3D12GraphicsCommandList* list, const float cameraPosition[3],
          const float cameraOrientation[4], float tanLeft, float tanRight,
          float tanDown, float tanUp, uint32_t width, uint32_t height) {
    if (!g_ready || !list) {
        return;
    }
    using namespace DirectX;
    const XMVECTOR orientation = XMVectorSet(cameraOrientation[0], cameraOrientation[1],
                                             cameraOrientation[2], cameraOrientation[3]);
    const XMMATRIX rotation = XMMatrixRotationQuaternion(orientation);
    const XMVECTOR camera = XMVectorSet(cameraPosition[0], cameraPosition[1], cameraPosition[2], 1.0f);
    const XMMATRIX view = XMMatrixInverse(nullptr, XMMatrixMultiply(rotation, XMMatrixTranslationFromVector(camera)));
    const XMMATRIX projection = XMMatrixPerspectiveOffCenterRH(
        std::tan(tanLeft), std::tan(tanRight), std::tan(tanDown), std::tan(tanUp), 0.05f, 200.0f);

    // Body is fixed in room space once the first valid head pose arrives.
    static bool haveBody = false;
    static XMVECTOR bodyOrigin{};
    static XMMATRIX bodyRotation = XMMatrixIdentity();
    if (!haveBody) {
        const float qw = cameraOrientation[3];
        const float qx = cameraOrientation[0];
        const float qy = cameraOrientation[1];
        const float qz = cameraOrientation[2];
        const float yaw = std::atan2(2.0f * (qw * qy + qx * qz),
                                     1.0f - 2.0f * (qy * qy + qz * qz));
        const XMMATRIX yawRotation = XMMatrixRotationY(yaw);
        const XMVECTOR forward = XMVector3TransformCoord(XMVectorSet(0, 0, -1, 0), yawRotation);
        const XMVECTOR up = XMVectorSet(0, 1, 0, 0);
        bodyOrigin = camera + forward * 1.2f - up * 0.9f;
        bodyRotation = yawRotation;
        haveBody = true;
        Log("mesh: body anchored at (%.2f,%.2f,%.2f) yaw=%.2f", XMVectorGetX(bodyOrigin),
            XMVectorGetY(bodyOrigin), XMVectorGetZ(bodyOrigin), yaw);
    }

    const XMVECTOR forward = XMVector3Rotate(XMVectorSet(0, 0, -1, 0), orientation);
    const XMVECTOR up = XMVector3Rotate(XMVectorSet(0, 1, 0, 0), orientation);
    const XMVECTOR right = XMVector3Rotate(XMVectorSet(1, 0, 0, 0), orientation);
    const float tanX = std::max(std::fabs(tanLeft), std::fabs(tanRight));
    const float tanY = std::max(std::fabs(tanDown), std::fabs(tanUp));

    void* mapped = nullptr;
    if (SUCCEEDED(g_vertexBuffer->Map(0, nullptr, &mapped)) && mapped) {
        Vertex* out = static_cast<Vertex*>(mapped);
        for (size_t base = 0; base + 2 < g_vertices.size(); base += 3) {
            float depths[3] = {};
            XMVECTOR rels[3];
            bool visible = true;
            float ndc[3][2] = {};
            for (size_t k = 0; k < 3; ++k) {
                const Vertex& source = g_vertices[base + k];
                const XMVECTOR local = XMVectorSet(source.position[0] * 0.01f,
                                                   source.position[1] * 0.01f,
                                                   source.position[2] * 0.01f, 0.0f);
                const XMVECTOR world = bodyOrigin + XMVector3TransformCoord(local, bodyRotation);
                rels[k] = world - camera;
                depths[k] = XMVectorGetX(XMVector3Dot(rels[k], forward));
                if (depths[k] <= 0.10f) {
                    visible = false;
                } else {
                    ndc[k][0] = XMVectorGetX(XMVector3Dot(rels[k], right)) / (depths[k] * tanX);
                    ndc[k][1] = XMVectorGetX(XMVector3Dot(rels[k], up)) / (depths[k] * tanY);
                    if (std::fabs(ndc[k][0]) > 2.5f || std::fabs(ndc[k][1]) > 2.5f) {
                        visible = false;
                    }
                }
            }
            for (size_t k = 0; k < 3; ++k) {
                const Vertex& source = g_vertices[base + k];
                out[base + k] = source;
                if (visible) {
                    out[base + k].position[0] = ndc[k][0];
                    out[base + k].position[1] = ndc[k][1];
                    out[base + k].position[2] = 0.5f;
                } else {
                    out[base + k].position[0] = 2.0f;
                    out[base + k].position[1] = 2.0f;
                    out[base + k].position[2] = 0.5f;
                }
            }
        }
        g_vertexBuffer->Unmap(0, nullptr);
    }

    float data[4] = {0.9f, 0.2f, 0.2f, 1.0f};
    D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height),
                            0.0f, 1.0f};
    D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->SetGraphicsRootSignature(g_root);
    list->SetGraphicsRoot32BitConstants(0, 4, data, 0);
    list->IASetVertexBuffers(0, 1, &g_vertexView);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->SetPipelineState(g_pso);
    list->DrawInstanced(g_vertexCount, 1, 0, 0);
}

}  // namespace tsv::mesh
