#pragma once

// The few layouts of AMD's FidelityFX API (ffx_api.h, ffx_api_types.h, ffx_upscale.h, SDK
// 1.1.x, the version the game ships: amd_fidelityfx_dx12.dll 1.0.1.41314) that the mod needs to
// read the game's FSR calls (render/UpscaleGame.cpp). Only the layouts, no AMD code; the game's
// own signed DLL does the work, so the driver's FSR 4 upgrade still applies.
//
// This file is part of the FidelityFX SDK.
// Copyright (C) 2024 Advanced Micro Devices, Inc.
// Permission is hereby granted, free of charge, to any person obtaining a copy of this
// software and associated documentation files (the "Software"), to deal in the Software
// without restriction, including without limitation the rights to use, copy, modify, merge,
// publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons
// to whom the Software is furnished to do so, subject to the following conditions:
// The above copyright notice and this permission notice shall be included in all copies or
// substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
// INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR
// PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE
// FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
// OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
// DEALINGS IN THE SOFTWARE.

#include <cstddef>
#include <cstdint>

namespace tsv::ffx {

using StructType = uint64_t;
using Context = void*;
using ReturnCode = uint32_t;

inline constexpr ReturnCode kOk = 0;
inline constexpr StructType kQueryGetProviderVersion = 6u;         // FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION
inline constexpr StructType kCreateContextUpscale = 0x00010000u;   // FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE
inline constexpr StructType kDispatchUpscale = 0x00010001u;        // FFX_API_DISPATCH_DESC_TYPE_UPSCALE
inline constexpr uint32_t kEffectMask = 0xffff0000u;                // FFX_API_EFFECT_MASK
inline constexpr uint32_t kEffectUpscale = 0x00010000u;             // FFX_API_EFFECT_ID_UPSCALE

struct Header {
    StructType type;
    Header* next;
};

struct Dimensions2D {
    uint32_t width;
    uint32_t height;
};

struct FloatCoords2D {
    float x;
    float y;
};

struct ResourceDescription {
    uint32_t type;
    uint32_t format;
    uint32_t width;      // or size
    uint32_t height;     // or stride
    uint32_t depth;      // or alignment
    uint32_t mipCount;
    uint32_t flags;
    uint32_t usage;
};

struct Resource {
    void* resource;
    ResourceDescription description;
    uint32_t state;
};

struct CreateContextDescUpscale {
    Header header;
    uint32_t flags;
    Dimensions2D maxRenderSize;
    Dimensions2D maxUpscaleSize;
    void* fpMessage;
};

struct DispatchDescUpscale {
    Header header;
    void* commandList;
    Resource color;
    Resource depth;
    Resource motionVectors;
    Resource exposure;
    Resource reactive;
    Resource transparencyAndComposition;
    Resource output;
    FloatCoords2D jitterOffset;
    FloatCoords2D motionVectorScale;
    Dimensions2D renderSize;
    Dimensions2D upscaleSize;
    bool enableSharpening;
    float sharpness;
    float frameTimeDelta;
    float preExposure;
    bool reset;
    float cameraNear;
    float cameraFar;
    float cameraFovAngleVertical;
    float viewSpaceToMetersFactor;
    uint32_t flags;
};

struct QueryGetProviderVersion {
    Header header;
    uint64_t versionId;
    const char* versionName;
};

// The layouts as the 64-bit SDK has them (x64 MSVC packing).
static_assert(sizeof(Header) == 16);
static_assert(sizeof(Resource) == 48);
static_assert(offsetof(DispatchDescUpscale, color) == 24);
static_assert(offsetof(DispatchDescUpscale, jitterOffset) == 24 + 7 * 48);
static_assert(offsetof(DispatchDescUpscale, renderSize) == 24 + 7 * 48 + 16);

using PfnCreateContext = ReturnCode (*)(Context* context, Header* desc, const void* memCb);
using PfnDestroyContext = ReturnCode (*)(Context* context, const void* memCb);
using PfnConfigure = ReturnCode (*)(Context* context, const Header* desc);
using PfnQuery = ReturnCode (*)(Context* context, Header* desc);
using PfnDispatch = ReturnCode (*)(Context* context, const Header* desc);

// Whether a dispatch's numbers look like a real upscale of a picture (for the log only: a
// layout that does not match the game's DLL gives numbers that fail this).
inline bool Plausible(const DispatchDescUpscale& d) {
    const auto size = [](const Dimensions2D& s) {
        return s.width >= 64 && s.width <= 16384 && s.height >= 64 && s.height <= 16384;
    };
    return d.header.type == kDispatchUpscale && size(d.renderSize) &&
           (d.upscaleSize.width == 0 || size(d.upscaleSize)) && d.jitterOffset.x > -2.0f &&
           d.jitterOffset.x < 2.0f && d.jitterOffset.y > -2.0f && d.jitterOffset.y < 2.0f;
}

}  // namespace tsv::ffx
