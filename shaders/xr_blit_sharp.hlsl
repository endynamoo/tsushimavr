// The game's image in the headset, sharpened (upscale.txt, render/Upscale.h, docs/UPSCALE.md):
// the blit of xr_blit.hlsl, with RCAS (robust contrast-adaptive sharpening) on the way. Each
// eye's image is sharpened on its own, with no history, so alternating eyes cannot mix.
// Straight code, as every shader of the mod (render/ShaderSet.h): no loops, no branches.
//
// RCAS is from AMD FidelityFX Super Resolution 1 (ffx_fsr1.h, FsrRcasF), written again here
// from its formula; the taps are bilinear at one source texel around the pixel, so the image
// is sharpened at the game's resolution however it is stretched into the headset.
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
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
Texture2D<float4> source : register(t0);
SamplerState linearSampler : register(s0);

// The blit's b2 (16 values in the root signature): x the strength 0..1, yz one source texel
// in uv (render/Upscale.h Constants).
cbuffer Sharp : register(b2) {
    float4 sharp;
};

static const float kLimit = 0.25 - 1.0 / 16.0;
static const float kEpsilon = 1.0 / 65536.0;

struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    VSOut output;
    output.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    output.uv = uv;
    return output;
}

float4 PSMain(VSOut input) : SV_Target {
    float2 texel = sharp.yz;
    float4 middle = source.Sample(linearSampler, input.uv);
    float3 e = middle.rgb;
    float3 b = source.Sample(linearSampler, input.uv + float2(0.0, -texel.y)).rgb;
    float3 d = source.Sample(linearSampler, input.uv + float2(-texel.x, 0.0)).rgb;
    float3 f = source.Sample(linearSampler, input.uv + float2(texel.x, 0.0)).rgb;
    float3 h = source.Sample(linearSampler, input.uv + float2(0.0, texel.y)).rgb;
    float3 mn4 = min(min(b, d), min(f, h));
    float3 mx4 = max(max(b, d), max(f, h));
    float3 hitMin = min(mn4, e) / (4.0 * mx4 + kEpsilon);
    float3 hitMax = (1.0 - max(mx4, e)) / (4.0 * mn4 - 4.0 - kEpsilon);
    float3 lobe3 = max(-hitMin, hitMax);
    float lobe = max(-kLimit, min(max(lobe3.r, max(lobe3.g, lobe3.b)), 0.0)) * saturate(sharp.x);
    float3 pixel = (lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0);
    return float4(saturate(pixel), middle.a);
}
