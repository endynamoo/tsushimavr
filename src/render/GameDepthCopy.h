#pragma once

#include <d3d12.h>

#include <cstdint>

// Copies the depth plane of a depth buffer into a texture of the mod's own (R32_TYPELESS, read
// as R32_FLOAT), for the gadget meshes' shader (docs/GAME-DEPTH-PLAN.md). Only ever READS the
// source: the copy's own barriers move it from the state it is in to COPY_SOURCE and back,
// which is the one thing it does to it. Not used on the game's depth yet: game_depth.txt and a
// headset test first (the plan's steps 2 and 3); tests/game_depth_selftest.cpp runs it on a
// depth buffer of the game's format made by the test.
namespace tsv::gamedepth {

enum class CopyWay {
    Direct,  // CopyTextureRegion from the depth plane straight into the R32 texture
    Buffer,  // the depth plane into a buffer (its placed footprint), then into the texture
};

class DepthCopy {
public:
    DepthCopy() = default;
    DepthCopy(const DepthCopy&) = delete;
    DepthCopy& operator=(const DepthCopy&) = delete;
    ~DepthCopy() { Stop(); }

    // Records the copy of `source`'s depth plane on `list`. `state`: the source's state when
    // the list runs (and again after it). The mod's texture is made, or made again when the
    // size changes (the GPU must be done with the old one then). After the list runs it is in
    // PIXEL_SHADER_RESOURCE. False (nothing recorded) for a format without an R32 depth plane,
    // a multisampled source, or a texture that could not be made.
    bool Record(ID3D12Device* device, ID3D12GraphicsCommandList* list, ID3D12Resource* source,
                D3D12_RESOURCE_STATES state, CopyWay way = CopyWay::Direct);

    ID3D12Resource* Texture() const { return texture_; }
    uint32_t Width() const { return width_; }
    uint32_t Height() const { return height_; }

    // The GPU must not be using it.
    void Stop();

private:
    bool Prepare(ID3D12Device* device, uint32_t width, uint32_t height, bool buffer);

    ID3D12Resource* texture_ = nullptr;
    ID3D12Resource* buffer_ = nullptr;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint_{};
    uint32_t width_ = 0, height_ = 0;
    bool everCopied_ = false;  // a new texture is in COPY_DEST until its first copy
};

}  // namespace tsv::gamedepth
