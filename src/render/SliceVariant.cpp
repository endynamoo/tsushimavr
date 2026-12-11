// Mesh slicing, stage 1: root signatures, pipeline captures, the GS and the variants
// (SliceVariant.h; docs/MESH-SLICING.md).

#include "render/SliceVariant.h"

#include <windows.h>

#include <d3dcompiler.h>
#include <dxcapi.h>

#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace tsv::slicevariant {

// ---------------------------------------------------------------- root signatures

namespace {

template <typename Range>
bool RangesUse(const Range* ranges, UINT count, UINT space) {
    for (UINT i = 0; i < count; ++i) {
        if (ranges && ranges[i].RegisterSpace == space) return true;
    }
    return false;
}

template <typename Param>
bool SpaceTaken(const Param* params, UINT count, const D3D12_STATIC_SAMPLER_DESC* samplers,
                UINT samplerCount, UINT space) {
    for (UINT i = 0; i < count; ++i) {
        const Param& p = params[i];
        switch (p.ParameterType) {
        case D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE:
            if (RangesUse(p.DescriptorTable.pDescriptorRanges, p.DescriptorTable.NumDescriptorRanges,
                          space)) {
                return true;
            }
            break;
        case D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS:
            if (p.Constants.RegisterSpace == space) return true;
            break;
        default:
            if (p.Descriptor.RegisterSpace == space) return true;
            break;
        }
    }
    for (UINT i = 0; i < samplerCount; ++i) {
        if (samplers && samplers[i].RegisterSpace == space) return true;
    }
    return false;
}

template <typename Param>
Param CutParam() {
    Param p{};
    p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    p.Constants.ShaderRegister = 0;
    p.Constants.RegisterSpace = slice::kCutSpace;
    p.Constants.Num32BitValues = slice::kCutConstants;
    p.ShaderVisibility = D3D12_SHADER_VISIBILITY_GEOMETRY;
    return p;
}

std::string Hr(const char* what, HRESULT hr) {
    char text[96];
    std::snprintf(text, sizeof(text), "%s failed (0x%08lX)", what, static_cast<unsigned long>(hr));
    return text;
}

}  // namespace

bool AppendCutConstants(const void* blob, size_t size, const slice::RootSigInfo& info,
                        ID3DBlob** out, uint32_t* param, std::string* why) {
    *out = nullptr;
    ID3D12VersionedRootSignatureDeserializer* reader = nullptr;
    HRESULT hr = D3D12CreateVersionedRootSignatureDeserializer(blob, size, IID_PPV_ARGS(&reader));
    if (FAILED(hr) || !reader) {
        *why = Hr("reading it", hr);
        return false;
    }
    const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* d = reader->GetUnconvertedRootSignatureDesc();
    bool done = false;
    if (!d) {
        *why = "no description";
    } else {
        D3D12_VERSIONED_ROOT_SIGNATURE_DESC next = *d;
        std::vector<D3D12_ROOT_PARAMETER> params0;
        std::vector<D3D12_ROOT_PARAMETER1> params1;
        bool taken = false;
        uint32_t count = 0;
        if (d->Version == D3D_ROOT_SIGNATURE_VERSION_1_0) {
            const auto& v = d->Desc_1_0;
            count = v.NumParameters;
            taken = SpaceTaken(v.pParameters, v.NumParameters, v.pStaticSamplers,
                               v.NumStaticSamplers, slice::kCutSpace);
        } else if (d->Version == D3D_ROOT_SIGNATURE_VERSION_1_1) {
            const auto& v = d->Desc_1_1;
            count = v.NumParameters;
            taken = SpaceTaken(v.pParameters, v.NumParameters, v.pStaticSamplers,
                               v.NumStaticSamplers, slice::kCutSpace);
        }
        slice::RootSigInfo checked = info;
        if (!checked.parsed) checked.version = 0;
        const slice::AppendPlan plan = slice::PlanAppend(checked, taken);
        if (d->Version != D3D_ROOT_SIGNATURE_VERSION_1_0 &&
            d->Version != D3D_ROOT_SIGNATURE_VERSION_1_1) {
            *why = "version 1.2 or later (not handled)";
        } else if (!plan.ok) {
            *why = plan.why;
        } else if (plan.param != count) {
            *why = "its parameter count differs from the parse";
        } else {
            if (d->Version == D3D_ROOT_SIGNATURE_VERSION_1_0) {
                const auto& v = d->Desc_1_0;
                params0.assign(v.pParameters, v.pParameters + v.NumParameters);
                params0.push_back(CutParam<D3D12_ROOT_PARAMETER>());
                next.Desc_1_0.NumParameters = static_cast<UINT>(params0.size());
                next.Desc_1_0.pParameters = params0.data();
                next.Desc_1_0.Flags &= ~D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS;
            } else {
                const auto& v = d->Desc_1_1;
                params1.assign(v.pParameters, v.pParameters + v.NumParameters);
                params1.push_back(CutParam<D3D12_ROOT_PARAMETER1>());
                next.Desc_1_1.NumParameters = static_cast<UINT>(params1.size());
                next.Desc_1_1.pParameters = params1.data();
                next.Desc_1_1.Flags &= ~D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS;
            }
            ID3DBlob* error = nullptr;
            hr = D3D12SerializeVersionedRootSignature(&next, out, &error);
            if (error) error->Release();
            if (FAILED(hr) || !*out) {
                *why = Hr("serializing it", hr);
                if (*out) (*out)->Release();
                *out = nullptr;
            } else {
                *param = plan.param;
                *why = "appended";
                done = true;
            }
        }
    }
    reader->Release();
    return done;
}

// ---------------------------------------------------------------- captures

namespace {

using Bytes = std::shared_ptr<const std::vector<uint8_t>>;

// Shaders are shared by many pipelines: one copy each (by content).
std::mutex g_storeLock;
std::unordered_map<uint64_t, std::weak_ptr<const std::vector<uint8_t>>> g_store;

uint64_t Hash64(const uint8_t* p, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 1099511628211ull;
    }
    return h ^ (static_cast<uint64_t>(n) << 1);
}

Bytes Keep(const D3D12_SHADER_BYTECODE& b) {
    if (!b.pShaderBytecode || !b.BytecodeLength) return nullptr;
    const auto* p = static_cast<const uint8_t*>(b.pShaderBytecode);
    const uint64_t key = Hash64(p, b.BytecodeLength);
    std::lock_guard guard(g_storeLock);
    auto it = g_store.find(key);
    if (it != g_store.end()) {
        if (Bytes have = it->second.lock()) {
            if (have->size() == b.BytecodeLength) return have;
        }
    }
    Bytes made = std::make_shared<const std::vector<uint8_t>>(p, p + b.BytecodeLength);
    g_store[key] = made;
    return made;
}

D3D12_SHADER_BYTECODE View(const Bytes& b) {
    return b ? D3D12_SHADER_BYTECODE{b->data(), b->size()} : D3D12_SHADER_BYTECODE{};
}

}  // namespace

struct Captured {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    Bytes vs, ps;
    std::vector<D3D12_INPUT_ELEMENT_DESC> elements;
    std::vector<std::string> names;
    slice::ShaderInfo vsInfo;
    ~Captured() {
        if (desc.pRootSignature) desc.pRootSignature->Release();
    }
};

namespace {

// The checks and copies common to both ways in. `d` is filled from the game's description;
// its pointers are the game's until here.
const Captured* Finish(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& d, const char** why) {
    if (!d.VS.pShaderBytecode || !d.VS.BytecodeLength) {
        *why = "no VS";
        return nullptr;
    }
    if (d.GS.BytecodeLength || d.HS.BytecodeLength || d.DS.BytecodeLength) {
        *why = "a GS or tessellation already";
        return nullptr;
    }
    if (d.StreamOutput.NumEntries) {
        *why = "stream output";
        return nullptr;
    }
    if (d.PrimitiveTopologyType != D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE) {
        *why = "not triangles";
        return nullptr;
    }
    if (!d.pRootSignature) {
        *why = "no root signature given (one inside the shader)";
        return nullptr;
    }
    slice::ShaderInfo info;
    if (!slice::ParseShader(static_cast<const uint8_t*>(d.VS.pShaderBytecode), d.VS.BytecodeLength,
                            &info)) {
        *why = "the VS is not a container";
        return nullptr;
    }
    if (const char* refused = slice::GsRefusal(info)) {
        *why = refused;
        return nullptr;
    }
    auto* c = new Captured;
    c->vsInfo = info;
    c->desc = d;
    c->vs = Keep(d.VS);
    c->ps = Keep(d.PS);
    c->desc.VS = View(c->vs);
    c->desc.PS = View(c->ps);
    c->desc.GS = {};
    c->desc.HS = {};
    c->desc.DS = {};
    c->desc.StreamOutput = {};
    c->desc.CachedPSO = {};  // a cached blob is of the game's pipeline, not the variant
    const UINT n = d.InputLayout.pInputElementDescs ? d.InputLayout.NumElements : 0;
    c->names.reserve(n);
    for (UINT i = 0; i < n; ++i) {
        const D3D12_INPUT_ELEMENT_DESC& e = d.InputLayout.pInputElementDescs[i];
        c->names.emplace_back(e.SemanticName ? e.SemanticName : "");
    }
    c->elements.assign(d.InputLayout.pInputElementDescs, d.InputLayout.pInputElementDescs + n);
    for (UINT i = 0; i < n; ++i) c->elements[i].SemanticName = c->names[i].c_str();
    c->desc.InputLayout = {n ? c->elements.data() : nullptr, n};
    c->desc.pRootSignature->AddRef();
    *why = "captured";
    return c;
}

// d3dx12's defaults for what a stream leaves out.
D3D12_GRAPHICS_PIPELINE_STATE_DESC StreamDefaults() {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.BlendState.AlphaToCoverageEnable = FALSE;
    d.BlendState.IndependentBlendEnable = FALSE;
    for (auto& rt : d.BlendState.RenderTarget) {
        rt = {FALSE, FALSE, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE,
              D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_LOGIC_OP_NOOP,
              D3D12_COLOR_WRITE_ENABLE_ALL};
    }
    d.SampleMask = UINT_MAX;
    d.RasterizerState = {D3D12_FILL_MODE_SOLID, D3D12_CULL_MODE_BACK, FALSE,
                         D3D12_DEFAULT_DEPTH_BIAS, D3D12_DEFAULT_DEPTH_BIAS_CLAMP,
                         D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS, TRUE, FALSE, FALSE, 0,
                         D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF};
    const D3D12_DEPTH_STENCILOP_DESC op = {D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                                           D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS};
    d.DepthStencilState = {TRUE, D3D12_DEPTH_WRITE_MASK_ALL, D3D12_COMPARISON_FUNC_LESS, FALSE,
                           D3D12_DEFAULT_STENCIL_READ_MASK, D3D12_DEFAULT_STENCIL_WRITE_MASK, op, op};
    d.SampleDesc = {1, 0};
    d.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
    return d;
}

template <typename T>
constexpr size_t Sub() {
    struct alignas(void*) S {
        D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type;
        T inner;
    };
    return sizeof(S);
}

template <typename T>
T Inner(const uint8_t* at) {
    struct alignas(void*) S {
        D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type;
        T inner;
    };
    S s;
    std::memcpy(&s, at, sizeof(S));
    return s.inner;
}

}  // namespace

const Captured* CaptureGraphics(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc, const char** why) {
    return Finish(desc, why);
}

const Captured* CaptureStream(const D3D12_PIPELINE_STATE_STREAM_DESC& desc, const char** why) {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = StreamDefaults();
    const auto* p = static_cast<const uint8_t*>(desc.pPipelineStateSubobjectStream);
    const size_t total = desc.SizeInBytes;
    size_t at = 0;
    while (p && at + sizeof(uint32_t) <= total) {
        uint32_t type = 0;
        std::memcpy(&type, p + at, sizeof(type));
        const uint8_t* s = p + at;
        size_t step = 0;
        switch (type) {
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE:
            step = Sub<ID3D12RootSignature*>();
            if (at + step <= total) d.pRootSignature = Inner<ID3D12RootSignature*>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_HS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_GS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_AS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_MS: {
            step = Sub<D3D12_SHADER_BYTECODE>();
            if (at + step > total) break;
            const D3D12_SHADER_BYTECODE b = Inner<D3D12_SHADER_BYTECODE>(s);
            if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS) d.VS = b;
            if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS) d.PS = b;
            if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DS) d.DS = b;
            if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_HS) d.HS = b;
            if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_GS) d.GS = b;
            if ((type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CS ||
                 type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_AS ||
                 type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_MS) &&
                b.BytecodeLength) {
                *why = "a compute, amplification or mesh shader";
                return nullptr;
            }
            break;
        }
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_STREAM_OUTPUT:
            step = Sub<D3D12_STREAM_OUTPUT_DESC>();
            if (at + step <= total) d.StreamOutput = Inner<D3D12_STREAM_OUTPUT_DESC>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND:
            step = Sub<D3D12_BLEND_DESC>();
            if (at + step <= total) d.BlendState = Inner<D3D12_BLEND_DESC>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK:
            step = Sub<UINT>();
            if (at + step <= total) d.SampleMask = Inner<UINT>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER:
            step = Sub<D3D12_RASTERIZER_DESC>();
            if (at + step <= total) d.RasterizerState = Inner<D3D12_RASTERIZER_DESC>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL:
            step = Sub<D3D12_DEPTH_STENCIL_DESC>();
            if (at + step <= total) d.DepthStencilState = Inner<D3D12_DEPTH_STENCIL_DESC>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL1: {
            step = Sub<D3D12_DEPTH_STENCIL_DESC1>();
            if (at + step > total) break;
            const D3D12_DEPTH_STENCIL_DESC1 one = Inner<D3D12_DEPTH_STENCIL_DESC1>(s);
            if (one.DepthBoundsTestEnable) {
                *why = "a depth-bounds test (not in a graphics description)";
                return nullptr;
            }
            d.DepthStencilState = {one.DepthEnable,      one.DepthWriteMask,  one.DepthFunc,
                                   one.StencilEnable,    one.StencilReadMask, one.StencilWriteMask,
                                   one.FrontFace,        one.BackFace};
            break;
        }
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT:
            step = Sub<D3D12_INPUT_LAYOUT_DESC>();
            if (at + step <= total) d.InputLayout = Inner<D3D12_INPUT_LAYOUT_DESC>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_IB_STRIP_CUT_VALUE:
            step = Sub<D3D12_INDEX_BUFFER_STRIP_CUT_VALUE>();
            if (at + step <= total) d.IBStripCutValue = Inner<D3D12_INDEX_BUFFER_STRIP_CUT_VALUE>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY:
            step = Sub<D3D12_PRIMITIVE_TOPOLOGY_TYPE>();
            if (at + step <= total) d.PrimitiveTopologyType = Inner<D3D12_PRIMITIVE_TOPOLOGY_TYPE>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS: {
            step = Sub<D3D12_RT_FORMAT_ARRAY>();
            if (at + step > total) break;
            const D3D12_RT_FORMAT_ARRAY f = Inner<D3D12_RT_FORMAT_ARRAY>(s);
            d.NumRenderTargets = f.NumRenderTargets;
            for (int i = 0; i < 8; ++i) d.RTVFormats[i] = f.RTFormats[i];
            break;
        }
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL_FORMAT:
            step = Sub<DXGI_FORMAT>();
            if (at + step <= total) d.DSVFormat = Inner<DXGI_FORMAT>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_DESC:
            step = Sub<DXGI_SAMPLE_DESC>();
            if (at + step <= total) d.SampleDesc = Inner<DXGI_SAMPLE_DESC>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_NODE_MASK:
            step = Sub<UINT>();
            if (at + step <= total) d.NodeMask = Inner<UINT>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CACHED_PSO:
            step = Sub<D3D12_CACHED_PIPELINE_STATE>();  // dropped (Finish)
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_FLAGS:
            step = Sub<D3D12_PIPELINE_STATE_FLAGS>();
            if (at + step <= total) d.Flags = Inner<D3D12_PIPELINE_STATE_FLAGS>(s);
            break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VIEW_INSTANCING: {
            step = Sub<D3D12_VIEW_INSTANCING_DESC>();
            if (at + step > total) break;
            if (Inner<D3D12_VIEW_INSTANCING_DESC>(s).ViewInstanceCount) {
                *why = "view instancing";
                return nullptr;
            }
            break;
        }
        default:
            *why = "a stream subobject a graphics description cannot hold";
            return nullptr;
        }
        if (!step || at + step > total) {
            *why = "a stream cut short";
            return nullptr;
        }
        at += step;
    }
    return Finish(d, why);
}

void Release(const Captured* c) {
    delete c;
}

const slice::ShaderInfo& VsOf(const Captured& c) {
    return c.vsInfo;
}

size_t BytesOf(const Captured& c) {
    // Shared shaders counted once per capture: an upper bound.
    return sizeof(Captured) + (c.vs ? c.vs->size() : 0) + (c.ps ? c.ps->size() : 0) +
           c.elements.size() * (sizeof(D3D12_INPUT_ELEMENT_DESC) + 16);
}

// ---------------------------------------------------------------- the GS

namespace {

std::mutex g_dxcLock;
bool g_dxcTried = false;
DxcCreateInstanceProc g_dxcCreate = nullptr;
bool g_dxilSigner = false;

void LoadDxc(const std::wstring& dir) {
    std::lock_guard guard(g_dxcLock);
    if (g_dxcTried) return;
    g_dxcTried = true;
    // dxil.dll signs what dxcompiler makes; it is loaded by name, so it goes first.
    HMODULE dxil = dir.empty() ? nullptr : LoadLibraryW((dir + L"\\dxil.dll").c_str());
    if (!dxil) dxil = LoadLibraryW(L"dxil.dll");
    g_dxilSigner = dxil != nullptr;
    HMODULE dxc = dir.empty() ? nullptr : LoadLibraryW((dir + L"\\dxcompiler.dll").c_str());
    if (!dxc) dxc = LoadLibraryW(L"dxcompiler.dll");
    if (dxc) {
        g_dxcCreate = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(dxc, "DxcCreateInstance"));
    }
}

bool Signed(const std::vector<uint8_t>& b) {
    if (b.size() < 20) return false;
    for (int i = 4; i < 20; ++i) {
        if (b[i]) return true;
    }
    return false;
}

std::string FirstLine(const char* text) {
    if (!text) return std::string();
    std::string s(text);
    const size_t end = s.find('\n');
    if (end != std::string::npos) s.resize(end);
    return s.size() > 200 ? s.substr(0, 200) : s;
}

bool Fxc(const std::string& source, std::vector<uint8_t>* out, std::string* why) {
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    const HRESULT hr = D3DCompile(source.data(), source.size(), "slice_gs", nullptr, nullptr, "main",
                                  "gs_5_1", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    bool ok = SUCCEEDED(hr) && code;
    if (ok) {
        const auto* p = static_cast<const uint8_t*>(code->GetBufferPointer());
        out->assign(p, p + code->GetBufferSize());
        *why = "fxc gs_5_1";
    } else {
        *why = Hr("fxc", hr) + ": " +
               FirstLine(errors ? static_cast<const char*>(errors->GetBufferPointer()) : nullptr);
    }
    if (code) code->Release();
    if (errors) errors->Release();
    return ok;
}

bool Dxc(const std::string& source, const std::wstring& dir, std::vector<uint8_t>* out,
         std::string* why) {
    LoadDxc(dir);
    if (!g_dxcCreate) {
        *why = "DXIL: no dxcompiler.dll in the game's folder or on the search path";
        return false;
    }
    IDxcCompiler3* compiler = nullptr;
    HRESULT hr = g_dxcCreate(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler));
    if (FAILED(hr) || !compiler) {
        *why = Hr("DxcCreateInstance", hr);
        return false;
    }
    DxcBuffer buffer{source.data(), source.size(), DXC_CP_UTF8};
    LPCWSTR args[] = {L"-T", L"gs_6_0", L"-E", L"main", L"-O3"};
    IDxcResult* result = nullptr;
    hr = compiler->Compile(&buffer, args, static_cast<UINT32>(std::size(args)), nullptr,
                           IID_PPV_ARGS(&result));
    bool ok = false;
    if (SUCCEEDED(hr) && result) {
        HRESULT status = E_FAIL;
        result->GetStatus(&status);
        IDxcBlob* object = nullptr;
        if (SUCCEEDED(status) &&
            SUCCEEDED(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr)) &&
            object && object->GetBufferSize()) {
            const auto* p = static_cast<const uint8_t*>(object->GetBufferPointer());
            out->assign(p, p + object->GetBufferSize());
            ok = Signed(*out);
            *why = ok ? "dxc gs_6_0 (signed)"
                      : "dxc gs_6_0 made it, but it is NOT signed (no dxil.dll next to it)";
        } else {
            IDxcBlobUtf8* errors = nullptr;
            result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
            *why = Hr("dxc", status) + ": " +
                   FirstLine(errors ? errors->GetStringPointer() : nullptr);
            if (errors) errors->Release();
        }
        if (object) object->Release();
    } else {
        *why = Hr("dxc Compile", hr);
    }
    if (result) result->Release();
    compiler->Release();
    return ok;
}

}  // namespace

bool CompileGs(const slice::ShaderInfo& vs, bool linkTest, const std::wstring& dir,
               std::vector<uint8_t>* out, std::string* why) {
    out->clear();
    if (const char* refused = slice::GsRefusal(vs)) {
        *why = refused;
        return false;
    }
    const std::string source = slice::GsSource(vs, linkTest);
    const bool ok = vs.kind == slice::Container::Dxil ? Dxc(source, dir, out, why)
                                                       : Fxc(source, out, why);
    if (!ok && !dir.empty()) {
        // For an offline build (the doc's plan B: compiled per signature, shipped in the DLL).
        wchar_t name[64];
        std::swprintf(name, 64, L"\\slice_gs_%08X%s.hlsl", vs.hash, linkTest ? L"_link" : L"");
        FILE* f = nullptr;
        if (_wfopen_s(&f, (dir + name).c_str(), L"wb") == 0 && f) {
            std::fwrite(source.data(), 1, source.size(), f);
            std::fclose(f);
            char note[48];
            std::snprintf(note, sizeof(note), " (written to slice_gs_%08X%s.hlsl)", vs.hash,
                          linkTest ? "_link" : "");
            *why += note;
        }
    }
    return ok;
}

bool BuildVariant(ID3D12Device* device, const Captured& c, const std::vector<uint8_t>& gs,
                  ID3D12PipelineState** out, std::string* why) {
    *out = nullptr;
    if (!device || gs.empty()) {
        *why = "no device or no GS";
        return false;
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = c.desc;
    d.GS = {gs.data(), gs.size()};
    const HRESULT hr = device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(out));
    if (FAILED(hr) || !*out) {
        *why = Hr("CreateGraphicsPipelineState", hr);
        if (*out) (*out)->Release();
        *out = nullptr;
        return false;
    }
    *why = "built";
    return true;
}

}  // namespace tsv::slicevariant
