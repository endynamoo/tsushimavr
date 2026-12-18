#pragma once

#include <d3d12.h>

#include <vector>

#include "render/GadgetMeshData.h"
#include "render/GameDepth.h"
#include "render/ShaderSet.h"

// Draws the torso gadgets' meshes (render/GadgetMeshData.h) over an image, like the scabbard's
// highlight: its own pipeline, no depth (a face turned away is see-through), on top of the
// game's image. Shaders: shaders/gadget_mesh.hlsl.
namespace tsv::gadgetmesh {

struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// The game's depth for the image the meshes are drawn over (docs/GAME-DEPTH-PLAN.md): a
// shader-readable R32 texture (R32_TYPELESS or R32_FLOAT) of the game's reverse-Z depth, and
// how to read it (render/GameDepth.h). A mesh's pixel behind the game's surface is not drawn.
struct GameDepthInput {
    ID3D12Resource* texture = nullptr;
    gamedepth::Params params;
    // The stand-in shapes of his arms and torso (kOccluderBall, kOccluderTube; not the finger
    // bones, kOccluderFinger) are left out when this depth is used: it has his real arms and armour, which the shapes only
    // approximate (too thick or thin, they hid gadgets wrongly or let them show through).
    // game_depth.txt's occluders=keep sets it false.
    bool dropOccluders = true;
    // game_depth.txt edge=soft (gamedepth::SoftKeep): the test fades over fadeCm around the bias,
    // mixed over the 2 x 2 depth texels around each pixel; false: 1 or 0 at the nearest texel.
    bool softEdge = false;
    float fadeCm = gamedepth::kDefaultFadeCm;
    // A made frame (game_fg.txt overlay_hold): its pixel is where the newer image, whose depth
    // this is, had it moved by the camera's turn (render/FgOverlayHold.h ShiftPixels): the depth
    // is read that many target pixels back. 0 on a real image.
    float movedX = 0.0f;
    float movedY = 0.0f;
};

// One set of meshes and a pipeline, for render targets of one format: the headset's (the free
// functions below) and the window's for recordings (render/FrameCapture.cpp).
class Painter {
public:
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    // Creates the pipeline and the meshes' vertex buffer for render targets of `format`. Call
    // it and Draw on one thread. `directory` (the game's, may be empty): its
    // assets/gadget_models.bin replaces the shapes it has with the game's own models.
    // `fromGame`: how many it replaced.
    bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error,
                    const wchar_t* directory = nullptr, int* fromGame = nullptr);
    // The same with the models already read (null: our own shapes only). The self-test's way.
    bool InitializeWith(ID3D12Device* device, DXGI_FORMAT format, const Models* models,
                        Error* error);
    bool Ready() const { return pso_ != nullptr; }

    // The file's textures are copied to the GPU after Initialize, on a queue of the painter's
    // own, without waiting: until the copy is done (a frame or two), a textured part is drawn
    // in its vertices' colours. Whether it is done, waiting up to `waitMs` for it. False when
    // there are none, or they could not be made (the vertices' colours, then, for good).
    bool TexturesReady(uint32_t waitMs = 0);
    int Textures() const { return static_cast<int>(textures_.size()); }

    // For the self-test: the pipeline from this kind of shader only (render/ShaderSet.h).
    // Before Initialize.
    void OnlyShaders(shaders::Kind kind) {
        onlyKind_ = kind;
        onlyOne_ = true;
    }

    // The viewport and scissor have to be set already; `target` (width x height) is the
    // render target, set again afterwards without depth. The meshes have a depth buffer of
    // their own (cleared here), so a part behind another is hidden; the image is under them
    // all. Changes the root signature, the pipeline, the topology, the vertex buffer and the
    // descriptor heaps (its own textures'): a draw after it that samples from a heap of its
    // own has to set that heap again.
    // `scene`: the game's image the target was blitted from (shader-readable), to light the
    // gadgets by; null for the old light. `gameDepth`: the game's depth for that image (null,
    // or params.w = kOff: not used, the meshes are over all of the game's image).
    // `sceneIsLightCamera`: `scene` is the image of the light camera the instances were
    // projected with (Instance spot zw: native stereo's left eye, for the right eye), not
    // this image's own (spot xy).
    void Draw(ID3D12GraphicsCommandList* list, const Shown& shown,
              D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width, uint32_t height,
              ID3D12Resource* scene = nullptr, const GameDepthInput* gameDepth = nullptr,
              bool sceneIsLightCamera = false);

    // The GPU must not be using it.
    void Stop();

    // The headset's painter (render/GadgetMesh.cpp Headset()): RuntimeShapeOnGpu reports its uploads.
    void MarkHeadset() { headset_ = true; }

private:
    bool Fail(Error* error, const char* step, HRESULT result);
    bool Depth(uint32_t width, uint32_t height);
    HRESULT MakeTextures(const std::vector<Texture>& textures, const char** step);
    // The runtime shapes (SetRuntimeShape): a new version copied to the GPU at the next Draw.
    void UpdateRuntime();
    void EndUpload(bool done);

    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
    ID3D12Resource* vertices_ = nullptr;
    D3D12_VERTEX_BUFFER_VIEW view_{};
    Range ranges_[kShapes];
    std::vector<Part> parts_;
    Range partRanges_[kShapes];
    ID3D12Device* device_ = nullptr;
    ID3D12Resource* depth_ = nullptr;
    ID3D12DescriptorHeap* dsvHeap_ = nullptr;
    uint32_t depthWidth_ = 0, depthHeight_ = 0;

    // The textures: a shader-visible heap whose first view is a null one (for a part with no
    // texture, whose colour does not use it), then one view per texture.
    ID3D12DescriptorHeap* srvHeap_ = nullptr;
    UINT srvSize_ = 0;
    // Views of the scene's image, after the textures': a ring, so an image still in flight
    // keeps its own.
    static constexpr UINT kSceneViews = 8;
    UINT sceneBase_ = 0;
    UINT sceneNext_ = 0;
    // Views of the game's depth, after the scene's: first a null one (no depth), then a ring.
    UINT depthBase_ = 0;
    UINT depthNext_ = 0;
    std::vector<ID3D12Resource*> textures_;
    bool texturesReady_ = false;
    // The copy to them, until it is done.
    struct Upload {
        ID3D12CommandQueue* queue = nullptr;
        ID3D12CommandAllocator* allocator = nullptr;
        ID3D12GraphicsCommandList* list = nullptr;
        ID3D12Fence* fence = nullptr;
        HANDLE event = nullptr;
        ID3D12Resource* buffer = nullptr;
    } upload_;

    // The runtime shapes' own vertex buffers (upload heap, as the meshes'), parts and textures, by
    // shape; a replaced buffer or texture is kept until Stop (an image in flight may still read it).
    // The textures are copied on a queue of their own (as the file's: not waited for); until the copy
    // is done each part is drawn in its vertices' colours. Their views: the heap's last
    // kMostRuntimeTextures slots (one runtime shape: kDeadBody).
    struct Runtime {
        ID3D12Resource* buffer = nullptr;
        D3D12_VERTEX_BUFFER_VIEW view{};
        uint32_t count = 0;
        uint32_t version = 0;
        std::vector<Part> parts;
        std::vector<ID3D12Resource*> textures;
        Upload upload;
        bool texturesReady = false;
    };
    bool RuntimeTexturesReady(Runtime& r);
    void UploadRuntimeTextures(const RuntimeModel& model, Runtime* r);
    Runtime runtime_[kShapes];
    std::vector<ID3D12Resource*> retired_;
    UINT runtimeBase_ = 0;  // the runtime textures' first view in srvHeap_
    bool headset_ = false;  // the headset's painter: its uploads are what RuntimeShapeOnGpu says

    shaders::Kind onlyKind_ = shaders::Kind::Dxil;
    bool onlyOne_ = false;
};

// torso_gadgets.txt `kunai_model own|game` (GadgetMeshData.h UseOwnKunai): every kunai drawn
// (kKunai, kKunaiWorn) with the mod's own kunai (kKunaiOwn; own, the default) or the models file's,
// for every painter at its next draw.

// The headset's painter.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error,
                const wchar_t* directory = nullptr, int* fromGame = nullptr);
bool Ready();
void Draw(ID3D12GraphicsCommandList* list, const Shown& shown, D3D12_CPU_DESCRIPTOR_HANDLE target,
          uint32_t width, uint32_t height, ID3D12Resource* scene = nullptr,
          const GameDepthInput* gameDepth = nullptr, bool sceneIsLightCamera = false);
void Stop();

}  // namespace tsv::gadgetmesh
