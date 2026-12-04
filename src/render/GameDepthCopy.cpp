#include "render/GameDepthCopy.h"

#include "render/GameDepth.h"

namespace tsv::gamedepth {
namespace {

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES before,
                                  D3D12_RESOURCE_STATES after, UINT subresource) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = resource;
    barrier.Transition.Subresource = subresource;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    return barrier;
}

template <class T>
void Release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

}  // namespace

bool DepthCopy::Prepare(ID3D12Device* device, uint32_t width, uint32_t height, bool buffer) {
    if (texture_ && (width_ != width || height_ != height)) {
        Stop();
    }
    if (!texture_) {
        D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = static_cast<DXGI_FORMAT>(kR32Typeless);
        desc.SampleDesc = {1, 0};
        if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&texture_)))) {
            texture_ = nullptr;
            return false;
        }
        width_ = width;
        height_ = height;
        everCopied_ = false;
        UINT rows = 0;
        UINT64 rowBytes = 0, total = 0;
        device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint_, &rows, &rowBytes, &total);
    }
    if (buffer && !buffer_) {
        D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = static_cast<UINT64>(footprint_.Footprint.RowPitch) * height_;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc = {1, 0};
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        // A buffer is in COMMON: the copy into it promotes it to COPY_DEST, and it decays back
        // to COMMON when the list is done.
        if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                   IID_PPV_ARGS(&buffer_)))) {
            buffer_ = nullptr;
            return false;
        }
    }
    return true;
}

bool DepthCopy::Record(ID3D12Device* device, ID3D12GraphicsCommandList* list,
                       ID3D12Resource* source, D3D12_RESOURCE_STATES state, CopyWay way) {
    if (!device || !list || !source) {
        return false;
    }
    const D3D12_RESOURCE_DESC desc = source->GetDesc();
    const CopyPlan plan = PlanCopy(static_cast<uint32_t>(desc.Format));
    if (!plan.ok || desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
        desc.SampleDesc.Count != 1 || desc.Width == 0 || desc.Width > 16384 || desc.Height == 0 ||
        desc.Height > 16384) {
        return false;
    }
    const bool viaBuffer = way == CopyWay::Buffer;
    if (!Prepare(device, static_cast<uint32_t>(desc.Width), desc.Height, viaBuffer)) {
        return false;
    }
    // Only the depth plane (subresource 0 with one mip and one slice) is touched.
    const UINT plane = plan.subresource;
    D3D12_RESOURCE_BARRIER before[2];
    UINT count = 0;
    if (state != D3D12_RESOURCE_STATE_COPY_SOURCE) {
        before[count++] = Transition(source, state, D3D12_RESOURCE_STATE_COPY_SOURCE, plane);
    }
    if (everCopied_) {
        before[count++] = Transition(texture_, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                     D3D12_RESOURCE_STATE_COPY_DEST, 0);
    }
    // A new texture is made in COPY_DEST, ready for its first copy.
    if (count) {
        list->ResourceBarrier(count, before);
    }

    D3D12_TEXTURE_COPY_LOCATION from{};
    from.pResource = source;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.SubresourceIndex = plane;
    D3D12_TEXTURE_COPY_LOCATION to{};
    to.pResource = texture_;
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    to.SubresourceIndex = 0;
    if (!viaBuffer) {
        list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    } else {
        D3D12_TEXTURE_COPY_LOCATION middle{};
        middle.pResource = buffer_;
        middle.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        middle.PlacedFootprint = footprint_;  // R32_TYPELESS: the depth plane's own layout
        list->CopyTextureRegion(&middle, 0, 0, 0, &from, nullptr);
        const D3D12_RESOURCE_BARRIER turn =
            Transition(buffer_, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE, 0);
        list->ResourceBarrier(1, &turn);
        list->CopyTextureRegion(&to, 0, 0, 0, &middle, nullptr);
        const D3D12_RESOURCE_BARRIER back =
            Transition(buffer_, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST, 0);
        list->ResourceBarrier(1, &back);
    }

    D3D12_RESOURCE_BARRIER after[2];
    count = 0;
    if (state != D3D12_RESOURCE_STATE_COPY_SOURCE) {
        after[count++] = Transition(source, D3D12_RESOURCE_STATE_COPY_SOURCE, state, plane);
    }
    after[count++] = Transition(texture_, D3D12_RESOURCE_STATE_COPY_DEST,
                                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, 0);
    list->ResourceBarrier(count, after);
    everCopied_ = true;
    return true;
}

void DepthCopy::Stop() {
    Release(texture_);
    Release(buffer_);
    width_ = height_ = 0;
    footprint_ = {};
    everCopied_ = false;
}

}  // namespace tsv::gamedepth
