#pragma once

// The game's depth for the mod's light effects (docs/JUTSU-FX.md): Ikazuchi's lightning and the Iai
// Flash's steel (Bolt.cpp), the fire of Chi-Homura, Onibi and the Spirit school (Flame.cpp) and a
// block's sparks (Sparks.cpp). The "3D treatment" the gadget meshes got (GadgetMesh.cpp,
// docs/GADGET-RENDER-PLAN.md), for effects that are light rather than surfaces:
//
// - Hidden behind the game's own nearer surfaces in each eye's image (the depth copied at the same
//   present as the image: capture::SlotDepth, render/GameDepth.h's reverse-Z and its cm), softly:
//   each effect fades over a few cm where it meets a surface (soft particles), its wide glow over
//   more, so a bolt that strikes a body glows round it rather than being cut.
// - Its light on the game's surfaces near it (a pool of firelight on the ground under a flame, the
//   struck lit blue): the scene's distance at each pixel against the effect's, the light falling off
//   with that 3D distance, added as a pool of the effect's colour (no extra pass, no copy of the
//   image; the image's own colour can not scale it in the same pass: blend factors are clamped to 1
//   on the headset's 8-bit images).
//
// What is shared: the views of the depth texture (a ring in one shader-visible heap, a new view each
// draw call: a view is a few bytes the CPU writes, and one kept for a texture that was since let go
// and made again could read freed memory), the root signature's shape (the effect's root constants at
// b0, the depth at t0 in a table, a point sampler at s0) and the shader's float4s `depth` and
// `target`. No allocation a frame.

#include <d3d12.h>

#include <cstdint>

namespace tsv::fxdepth {

// The game's depth for one image. Without one (nullptr, or no texture) the effects show over
// everything as before, and light nothing.
struct Input {
    ID3D12Resource* texture = nullptr;  // R32 (typeless or float), reverse-Z, as GameDepth.h's
    float params[4] = {};               // gamedepth::Params x, y, z, w (w 1e29 and over: off)
    float movedX = 0.0f;                // read this many target pixels back (a made frame)
    float movedY = 0.0f;
};

// The shader's float4 `depth`: cm = x / (d * y + z). Off: every pixel reads as the far plane
// (1e7 cm: nothing in front, nothing near to light).
inline constexpr float kFarCm = 1.0e7f;
inline void Fill(const Input* in, bool used, uint32_t width, uint32_t height, float depth[4], float target[4]) {
    if (used && in) {
        depth[0] = in->params[0];
        depth[1] = in->params[1];
        depth[2] = in->params[2];
        depth[3] = 1.0f;
        target[2] = in->movedX;
        target[3] = in->movedY;
    } else {
        depth[0] = kFarCm;
        depth[1] = 0.0f;
        depth[2] = 1.0f;
        depth[3] = 0.0f;
        target[2] = target[3] = 0.0f;
    }
    target[0] = width > 0 ? 1.0f / static_cast<float>(width) : 0.0f;
    target[1] = height > 0 ? 1.0f / static_cast<float>(height) : 0.0f;
}

// The root signature: `constants` 32-bit values at b0 (at most 63: the table takes one of the 64),
// a table of one SRV at t0, the point sampler at s0.
HRESULT MakeRoot(ID3D12Device* device, UINT constants, ID3D12RootSignature** out);

// The blend: the effect's light added, the image under it times (1 - alpha) (a dark core hides it;
// alpha 0: light only added). The image's own alpha stays.
void LightBlend(D3D12_RENDER_TARGET_BLEND_DESC* blend);

// The depth's views. For one device and thread.
class Views {
public:
    Views() = default;
    Views(const Views&) = delete;
    Views& operator=(const Views&) = delete;

    HRESULT Create(ID3D12Device* device);
    // Sets the heap and the table at root parameter `rootIndex` (the null view without a depth).
    // Returns whether the depth is used. The root signature has to be set already.
    bool Bind(ID3D12GraphicsCommandList* list, UINT rootIndex, const Input* in);
    void Stop();

private:
    // Views in the ring: a painter binds at most ~6 an eye (Flame.cpp: the fire's lists), so 64 last
    // several frames; the headset's thread waits for each frame's GPU work before the next.
    static constexpr UINT kRing = 64;
    ID3D12Device* device_ = nullptr;
    ID3D12DescriptorHeap* heap_ = nullptr;
    UINT size_ = 0;
    UINT next_ = 0;
};

}  // namespace tsv::fxdepth
