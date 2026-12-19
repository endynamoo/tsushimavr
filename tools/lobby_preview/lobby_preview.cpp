// The lobby's preview tool: the VR main menu's 3D lobby (src/render/MenuLobby.h's mesh and draw
// steps, shaders/menu_lobby.hlsl compiled as it is) drawn on the software device (WARP; --hw for
// the graphics card) into PNGs, from a few fixed cameras, so an art pass can be judged without
// the headset or the game. Not part of the mod's build (tools/lobby_preview/CMakeLists.txt).
//
//   lobby_preview <shaders folder> <output folder> [--prefix pass2-] [--time 12.5] [--only name]
//                 [--hw] [--no-panel] [--density 1] [--msaa 2] [--bench 30] [--bench-size 2150 2304]
//
// --bench N (with --hw): draws each picture N times at one eye's size in the headset (2150x2304)
// and prints the graphics card's time for one eye's draws and resolve, twice that for both.
//
// What it does NOT show: the headset's lenses and its two eyes, the compositor's quad layers
// (the panel here is a stand-in rectangle painted over the image, the lasers are left out).

#include <windows.h>

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wincodec.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "render/MenuLobby.h"

namespace ml = tsv::menulobby;
namespace mr = tsv::menurealm;

namespace {

struct Shot {
    const char* name;
    float eye[3];      // the lobby's space: x right, y up from the floor, -z ahead
    float yaw, pitch;  // degrees: left of ahead, up
    float fov;         // degrees across
    int width, height;
    bool panel;
};

// The panel as the menu places it for eyes 1.65 m up at the dais' middle.
constexpr float kEyeHeight = 1.65f;
constexpr float kPanelCentre[3] = {0.0f, kEyeHeight - 0.10f, -1.2f};
constexpr float kPanelSize[2] = {0.96f, 0.64f};

const Shot kShots[] = {
    {"1_player", {0.0f, kEyeHeight, 0.0f}, 0.0f, 4.0f, 104.0f, 1440, 1200, true},
    {"2_player_up", {0.0f, kEyeHeight, 0.0f}, 0.0f, 34.0f, 90.0f, 1280, 1100, true},
    {"3_player_right", {0.0f, kEyeHeight, 0.0f}, -42.0f, 8.0f, 90.0f, 1280, 1000, true},
    {"4_player_left", {0.0f, kEyeHeight, 0.0f}, 42.0f, 4.0f, 90.0f, 1280, 1000, true},
    {"5_player_down", {0.0f, kEyeHeight, 0.0f}, -20.0f, -38.0f, 90.0f, 1280, 1000, true},
    {"6_mask", {0.0f, kEyeHeight, 0.0f}, 0.0f, 39.0f, 34.0f, 1200, 1200, false},
    {"6b_horns", {0.0f, kEyeHeight, 0.0f}, 0.0f, 43.5f, 10.0f, 1600, 1000, false},  // the mask's horns, close
    {"7_torii", {0.25f, 1.60f, -0.15f}, 4.0f, 12.0f, 80.0f, 1280, 1000, true},
    {"8_overview", {-9.0f, 9.0f, 14.0f}, -22.0f, -18.0f, 80.0f, 1440, 900, true},
    {"9_behind", {0.0f, kEyeHeight, 0.0f}, 180.0f, 2.0f, 100.0f, 1280, 1000, false},
};

void Quaternion(float yawDeg, float pitchDeg, float q[4]) {
    const float y = yawDeg * 3.14159265f / 180.0f, p = pitchDeg * 3.14159265f / 180.0f;
    const float cy = std::cos(y / 2), sy = std::sin(y / 2), cp = std::cos(p / 2), sp = std::sin(p / 2);
    // yaw (about +Y) times pitch (about +X)
    q[0] = cy * sp;
    q[1] = sy * cp;
    q[2] = -sy * sp;
    q[3] = cy * cp;
}

bool SavePng(const std::wstring& path, const uint8_t* rgba, int width, int height) {
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return false;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    bool ok = SUCCEEDED(factory->CreateStream(&stream)) &&
              SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
              SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
              SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
              SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
              SUCCEEDED(frame->SetSize(width, height));
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    ok = ok && SUCCEEDED(frame->SetPixelFormat(&format));
    if (ok) {
        std::vector<uint8_t> bgr(static_cast<size_t>(width) * height * 3);
        for (int i = 0; i < width * height; ++i) {
            bgr[i * 3 + 0] = rgba[i * 4 + 2];
            bgr[i * 3 + 1] = rgba[i * 4 + 1];
            bgr[i * 3 + 2] = rgba[i * 4 + 0];
        }
        ok = SUCCEEDED(frame->WritePixels(height, width * 3, static_cast<UINT>(bgr.size()), bgr.data())) &&
             SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    }
    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    factory->Release();
    return ok;
}

ID3DBlob* Compile(const std::wstring& file, const char* entry, const char* target) {
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    const HRESULT hr = D3DCompileFromFile(file.c_str(), nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                          &code, &errors);
    if (errors) {
        std::printf("%s\n", static_cast<const char*>(errors->GetBufferPointer()));
        errors->Release();
    }
    if (FAILED(hr)) {
        std::printf("lobby_preview: %ls %s did not compile (0x%08X)\n", file.c_str(), entry, static_cast<unsigned>(hr));
        return nullptr;
    }
    return code;
}

// The panel's stand-in, painted over the image (the compositor draws the real one over the
// realm's layer): its dark back, an edge, a title and rows, about the menu's own.
void PaintPanel(std::vector<uint8_t>* image, int width, int height, const float eye[3], const float q[4], float tanX,
                float tanY) {
    static constexpr float kX[3] = {1, 0, 0}, kY[3] = {0, 1, 0}, kZ[3] = {0, 0, 1};
    float r[3], u[3], b[3];
    mr::Rotate(q, kX, r);
    mr::Rotate(q, kY, u);
    mr::Rotate(q, kZ, b);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const float tx = ((x + 0.5f) / width * 2.0f - 1.0f) * tanX, ty = (1.0f - (y + 0.5f) / height * 2.0f) * tanY;
            float d[3];
            for (int i = 0; i < 3; ++i) d[i] = r[i] * tx + u[i] * ty - b[i];
            if (d[2] >= -1.0e-5f) continue;
            const float t = (kPanelCentre[2] - eye[2]) / d[2];
            if (t <= 0.0f) continue;
            const float px = (eye[0] + d[0] * t - kPanelCentre[0]) / (0.5f * kPanelSize[0]);
            const float py = (eye[1] + d[1] * t - kPanelCentre[1]) / (0.5f * kPanelSize[1]);
            if (std::fabs(px) > 1.0f || std::fabs(py) > 1.0f) continue;
            uint8_t c[3] = {18, 6, 6};
            float alpha = 225.0f / 255.0f;
            const float ex = (1.0f - std::fabs(px)) * 0.5f * kPanelSize[0], ey = (1.0f - std::fabs(py)) * 0.5f * kPanelSize[1];
            if (ex < 0.004f || ey < 0.004f) {
                c[0] = 150, c[1] = 60, c[2] = 45, alpha = 1.0f;
            } else if (px > -0.9f && px < -0.1f) {
                // The left column: five rows 60 mm tall, 16 mm apart; the first one lit.
                const float fromTop = (1.0f - py) * 0.5f * kPanelSize[1] - 0.10f;
                const float row = fromTop / 0.076f;
                if (fromTop > 0.0f && row < 5.0f && row - std::floor(row) < 0.79f) {
                    const bool lit = row < 1.0f;
                    c[0] = lit ? 190 : 70, c[1] = lit ? 42 : 22, c[2] = lit ? 30 : 18, alpha = 0.98f;
                    // Its text, as a paper bar.
                    const float inRow = (row - std::floor(row)) / 0.79f;
                    if (inRow > 0.38f && inRow < 0.62f && px > -0.84f && px < -0.84f + 0.32f + 0.05f * std::floor(row)) {
                        c[0] = 240, c[1] = 226, c[2] = 210;
                    }
                }
            } else if (py > 0.72f && py < 0.86f && px > -0.9f && px < -0.2f) {
                c[0] = 240, c[1] = 226, c[2] = 210, alpha = 1.0f;
            }
            uint8_t* p = image->data() + (static_cast<size_t>(y) * width + x) * 4;
            for (int i = 0; i < 3; ++i) p[i] = static_cast<uint8_t>(p[i] * (1.0f - alpha) + c[i] * alpha + 0.5f);
        }
    }
}

std::wstring Wide(const char* s) {
    std::wstring w;
    for (; *s; ++s) w.push_back(static_cast<unsigned char>(*s));
    return w;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("lobby_preview <shaders folder> <output folder> [--prefix p] [--time s] [--only name] [--hw] [--no-panel] "
                    "[--density d]\n");
        return 2;
    }
    const std::wstring shaders = Wide(argv[1]), out = Wide(argv[2]);
    std::string prefix = "pass2-", only;
    float time = 12.5f, density = 1.0f;
    bool hardware = false, panelOn = true;
    int samples = ml::Settings().msaa, bench = 0, benchWidth = 2150, benchHeight = 2304;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--prefix" && i + 1 < argc) prefix = argv[++i];
        else if (a == "--time" && i + 1 < argc) time = static_cast<float>(std::atof(argv[++i]));
        else if (a == "--only" && i + 1 < argc) only = argv[++i];
        else if (a == "--density" && i + 1 < argc) density = static_cast<float>(std::atof(argv[++i]));
        else if (a == "--hw") hardware = true;
        else if (a == "--msaa" && i + 1 < argc) samples = std::atoi(argv[++i]);
        else if (a == "--bench" && i + 1 < argc) bench = std::atoi(argv[++i]);
        else if (a == "--bench-size" && i + 2 < argc) benchWidth = std::atoi(argv[++i]), benchHeight = std::atoi(argv[++i]);
        else if (a == "--no-panel") panelOn = false;
    }
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    if (FAILED(D3D11CreateDevice(nullptr, hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
                                 D3D11_SDK_VERSION, &device, nullptr, &context))) {
        std::printf("lobby_preview: no device\n");
        return 1;
    }
    ID3DBlob* vsCode = Compile(shaders + L"/menu_lobby.hlsl", "VSMain", "vs_5_0");
    ID3DBlob* psCode = Compile(shaders + L"/menu_lobby.hlsl", "PSMain", "ps_5_0");
    if (!vsCode || !psCode) return 1;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    device->CreateVertexShader(vsCode->GetBufferPointer(), vsCode->GetBufferSize(), nullptr, &vs);
    device->CreatePixelShader(psCode->GetBufferPointer(), psCode->GetBufferSize(), nullptr, &ps);
    std::vector<D3D11_INPUT_ELEMENT_DESC> layout = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (sizeof(ml::Vertex) >= 64) {
        layout.push_back({"TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, 52, D3D11_INPUT_PER_VERTEX_DATA, 0});
    }
    ID3D11InputLayout* inputLayout = nullptr;
    if (FAILED(device->CreateInputLayout(layout.data(), static_cast<UINT>(layout.size()), vsCode->GetBufferPointer(),
                                         vsCode->GetBufferSize(), &inputLayout))) {
        std::printf("lobby_preview: the input layout does not fit the shader\n");
        return 1;
    }

    const ml::Mesh mesh = ml::Build();
    const uint32_t flakes = ml::Flakes(density), embers = ml::Embers(density);
    std::printf("lobby_preview: %s\n", ml::Describe(mesh, flakes, embers, samples, 0, 0).c_str());
    D3D11_BUFFER_DESC vbDesc{};
    vbDesc.ByteWidth = static_cast<UINT>(mesh.v.size() * sizeof(ml::Vertex));
    vbDesc.Usage = D3D11_USAGE_IMMUTABLE;
    vbDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vbData{mesh.v.data()};
    ID3D11Buffer* vb = nullptr;
    device->CreateBuffer(&vbDesc, &vbData, &vb);
    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth = sizeof(ml::Constants);
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ID3D11Buffer* cb = nullptr;
    device->CreateBuffer(&cbDesc, nullptr, &cb);

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    ID3D11RasterizerState* rasterState = nullptr;
    device->CreateRasterizerState(&raster, &rasterState);
    D3D11_DEPTH_STENCIL_DESC depthDesc{};
    depthDesc.DepthEnable = TRUE;
    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depthDesc.DepthFunc = D3D11_COMPARISON_LESS;
    ID3D11DepthStencilState* depthWrite = nullptr;
    ID3D11DepthStencilState* depthRead = nullptr;
    ID3D11DepthStencilState* depthNone = nullptr;
    device->CreateDepthStencilState(&depthDesc, &depthWrite);
    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    device->CreateDepthStencilState(&depthDesc, &depthRead);
    depthDesc.DepthEnable = FALSE;
    device->CreateDepthStencilState(&depthDesc, &depthNone);
    D3D11_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ID3D11BlendState* opaque = nullptr;
    ID3D11BlendState* additive = nullptr;
    device->CreateBlendState(&blendDesc, &opaque);
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    device->CreateBlendState(&blendDesc, &additive);

    const mr::Anchor anchor;  // at the origin, facing -Z: the lobby's space is the world's
    int made = 0;
    for (const Shot& shot : kShots) {
        if (!only.empty() && only != shot.name) continue;
        const int w = bench ? benchWidth : shot.width, h = bench ? benchHeight : shot.height;
        // The headset's format (the log's `xr: swapchains ... format=29`): sRGB, so the shader's
        // linear colours are shown as the headset shows them.
        D3D11_TEXTURE2D_DESC colour{};
        colour.Width = w, colour.Height = h, colour.MipLevels = 1, colour.ArraySize = 1;
        colour.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        colour.SampleDesc = {static_cast<UINT>(samples), 0};
        colour.BindFlags = D3D11_BIND_RENDER_TARGET;
        ID3D11Texture2D* ms = nullptr;
        device->CreateTexture2D(&colour, nullptr, &ms);
        D3D11_TEXTURE2D_DESC depth = colour;
        depth.Format = DXGI_FORMAT_D32_FLOAT;
        depth.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Texture2D* ds = nullptr;
        device->CreateTexture2D(&depth, nullptr, &ds);
        D3D11_TEXTURE2D_DESC one = colour;
        one.SampleDesc = {1, 0};
        one.BindFlags = 0;
        ID3D11Texture2D* resolved = nullptr;
        device->CreateTexture2D(&one, nullptr, &resolved);
        one.Usage = D3D11_USAGE_STAGING;
        one.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ID3D11Texture2D* staging = nullptr;
        device->CreateTexture2D(&one, nullptr, &staging);
        ID3D11RenderTargetView* rtv = nullptr;
        ID3D11DepthStencilView* dsv = nullptr;
        device->CreateRenderTargetView(ms, nullptr, &rtv);
        device->CreateDepthStencilView(ds, nullptr, &dsv);
        const float black[4] = {0, 0, 0, 1};
        context->ClearRenderTargetView(rtv, black);
        context->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
        context->OMSetRenderTargets(1, &rtv, dsv);
        const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
        context->RSSetViewports(1, &viewport);
        context->RSSetState(rasterState);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        float q[4];
        Quaternion(shot.yaw, shot.pitch, q);
        const float tanX = std::tan(shot.fov * 0.5f * 3.14159265f / 180.0f);
        const float tanY = tanX * static_cast<float>(h) / static_cast<float>(w);
        ID3D11Query* disjoint = nullptr;
        ID3D11Query* begin = nullptr;
        ID3D11Query* end = nullptr;
        if (bench) {
            D3D11_QUERY_DESC qd{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
            device->CreateQuery(&qd, &disjoint);
            qd.Query = D3D11_QUERY_TIMESTAMP;
            device->CreateQuery(&qd, &begin);
            device->CreateQuery(&qd, &end);
            context->Begin(disjoint);
            context->End(begin);
        }

        const float floorY = 0.0f;
        const bool panel = shot.panel && panelOn;
        ml::Constants eye = ml::EyeConstants(shot.eye, q, -tanX, tanX, tanY, -tanY, floorY, anchor, time, 1.0f);
        const float panelQ[4] = {0, 0, 0, 1};
        if (panel) ml::SetPanel(&eye, kPanelCentre, panelQ, kPanelSize);
        const UINT stride = sizeof(ml::Vertex), offset = 0;
        auto draw = [&](const ml::Constants& k, const ml::Range& r, uint32_t instances, bool glow) {
            if (!r.count || !instances) return;
            context->UpdateSubresource(cb, 0, nullptr, &k, 0, 0);
            context->OMSetDepthStencilState(glow ? depthRead : depthWrite, 0);
            context->OMSetBlendState(glow ? additive : opaque, nullptr, 0xFFFFFFFF);
            context->DrawInstanced(r.count, instances, r.first, 0);
        };
        for (int pass = 0; pass < (bench ? bench : 1); ++pass) {
        context->ClearRenderTargetView(rtv, black);
        context->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
        context->IASetInputLayout(inputLayout);
        context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        context->VSSetShader(vs, nullptr, 0);
        context->PSSetShader(ps, nullptr, 0);
        context->VSSetConstantBuffers(0, 1, &cb);
        context->PSSetConstantBuffers(0, 1, &cb);
        for (int i = 0; i < ml::kSteps; ++i) {
            const ml::Step step = ml::StepAt(i, mesh, eye, panel, flakes, embers);
            draw(step.constants, step.range, step.instances, step.additive);
        }
        if (samples > 1) context->ResolveSubresource(resolved, 0, ms, 0, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
        else context->CopyResource(resolved, ms);
        }
        if (bench) {
            context->End(end);
            context->End(disjoint);
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
            UINT64 t0 = 0, t1 = 0;
            while (context->GetData(disjoint, &dj, sizeof(dj), 0) != S_OK) Sleep(1);
            while (context->GetData(begin, &t0, sizeof(t0), 0) != S_OK) Sleep(1);
            while (context->GetData(end, &t1, sizeof(t1), 0) != S_OK) Sleep(1);
            const double ms1 = dj.Frequency ? static_cast<double>(t1 - t0) * 1000.0 / static_cast<double>(dj.Frequency) / bench : 0.0;
            std::printf("lobby_preview: bench %s: %.3f ms an eye, %.3f ms both (%dx%d, MSAA %dx, %d passes%s)\n", shot.name, ms1,
                        2.0 * ms1, w, h, samples, bench, dj.Disjoint ? ", DISJOINT: not to be trusted" : "");
            disjoint->Release(), begin->Release(), end->Release();
        }
        context->CopyResource(staging, resolved);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
            std::vector<uint8_t> image(static_cast<size_t>(w) * h * 4);
            for (int y = 0; y < h; ++y) {
                std::memcpy(image.data() + static_cast<size_t>(y) * w * 4,
                            static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
                            static_cast<size_t>(w) * 4);
            }
            context->Unmap(staging, 0);
            if (panel) PaintPanel(&image, w, h, shot.eye, q, tanX, tanY);
            const std::wstring path = out + L"/" + Wide(prefix.c_str()) + Wide(shot.name) + L".png";
            const bool ok = SavePng(path, image.data(), w, h);
            std::printf("lobby_preview: %ls %s\n", path.c_str(), ok ? "written" : "NOT written");
            made += ok ? 1 : 0;
        }
        rtv->Release(), dsv->Release(), ms->Release(), ds->Release(), resolved->Release(), staging->Release();
    }
    std::printf("lobby_preview: %d images\n", made);
    return made > 0 ? 0 : 1;
}
