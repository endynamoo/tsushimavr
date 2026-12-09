// The game's image in the headset, upscaled by EASU (upscale.txt `fsr1`, render/Upscale.h,
// docs/HEADSET-RESOLUTION.md): the blit of xr_blit.hlsl with AMD FidelityFX Super Resolution
// 1's edge-adaptive spatial upsampler in place of the bilinear stretch. Each eye's image is
// upscaled on its own, with no history, so alternating eyes cannot mix.
//
// Adapted from ffx_fsr1.h (FsrEasuF, FsrEasuSetF, FsrEasuTapF, the non-packed 32-bit path) and
// ffx_a.h (APrxLoRcpF1, APrxLoRsqF1) of https://github.com/GPUOpen-Effects/FidelityFX-FSR,
// written as straight code (render/ShaderSet.h: no loops, no branches), without ffx_a.h's
// portability layer. The constants are FsrEasuCon's (upscale::Easu).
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

// The blit's b2 (16 values in the root signature): FsrEasuCon's con0..con3, as floats.
cbuffer Easu : register(b2) {
    float4 con0;
    float4 con1;
    float4 con2;
    float4 con3;
};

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

// ffx_a.h's low-precision approximations, from the float's bits.
float PrxLoRcp(float a) { return asfloat(0x7ef07ebbu - asuint(a)); }
float PrxLoRsq(float a) { return asfloat(0x5f347d74u - (asuint(a) >> 1u)); }

// FsrEasuSetF with its bilinear weight `w` given (the four calls' predicates in AMD's code).
void EasuSet(inout float2 dir, inout float len, float w, float lA, float lB, float lC, float lD,
             float lE) {
    float dc = lD - lC;
    float cb = lC - lB;
    float lenX = max(abs(dc), abs(cb));
    lenX = PrxLoRcp(lenX);
    float dirX = lD - lB;
    dir.x += dirX * w;
    lenX = saturate(abs(dirX) * lenX);
    lenX *= lenX;
    len += lenX * w;
    float ec = lE - lC;
    float ca = lC - lA;
    float lenY = max(abs(ec), abs(ca));
    lenY = PrxLoRcp(lenY);
    float dirY = lE - lA;
    dir.y += dirY * w;
    lenY = saturate(abs(dirY) * lenY);
    lenY *= lenY;
    len += lenY * w;
}

// FsrEasuTapF: one tap of the shaped, approximate Lanczos 2 kernel.
void EasuTap(inout float3 aC, inout float aW, float2 off, float2 dir, float2 len, float lob,
             float clp, float3 c) {
    float2 v;
    v.x = (off.x * (dir.x)) + (off.y * dir.y);
    v.y = (off.x * (-dir.y)) + (off.y * dir.x);
    v *= len;
    float d2 = v.x * v.x + v.y * v.y;
    d2 = min(d2, clp);
    float wB = (2.0 / 5.0) * d2 - 1.0;
    float wA = lob * d2 - 1.0;
    wB *= wB;
    wA *= wA;
    wB = (25.0 / 16.0) * wB - (25.0 / 16.0 - 1.0);
    float w = wB * wA;
    aC += c * w;
    aW += w;
}

float4 PSMain(VSOut input) : SV_Target {
    // FsrEasuF.
    float2 ip = floor(input.position.xy);
    float2 pp = ip * con0.xy + con0.zw;
    float2 fp = floor(pp);
    pp -= fp;
    float2 p0 = fp * con1.xy + con1.zw;
    float2 p1 = p0 + con2.xy;
    float2 p2 = p0 + con2.zw;
    float2 p3 = p0 + con3.xy;
    float4 bczzR = source.GatherRed(linearSampler, p0);
    float4 bczzG = source.GatherGreen(linearSampler, p0);
    float4 bczzB = source.GatherBlue(linearSampler, p0);
    float4 ijfeR = source.GatherRed(linearSampler, p1);
    float4 ijfeG = source.GatherGreen(linearSampler, p1);
    float4 ijfeB = source.GatherBlue(linearSampler, p1);
    float4 klhgR = source.GatherRed(linearSampler, p2);
    float4 klhgG = source.GatherGreen(linearSampler, p2);
    float4 klhgB = source.GatherBlue(linearSampler, p2);
    float4 zzonR = source.GatherRed(linearSampler, p3);
    float4 zzonG = source.GatherGreen(linearSampler, p3);
    float4 zzonB = source.GatherBlue(linearSampler, p3);
    float4 bczzL = bczzB * 0.5 + (bczzR * 0.5 + bczzG);
    float4 ijfeL = ijfeB * 0.5 + (ijfeR * 0.5 + ijfeG);
    float4 klhgL = klhgB * 0.5 + (klhgR * 0.5 + klhgG);
    float4 zzonL = zzonB * 0.5 + (zzonR * 0.5 + zzonG);
    float bL = bczzL.x;
    float cL = bczzL.y;
    float iL = ijfeL.x;
    float jL = ijfeL.y;
    float fL = ijfeL.z;
    float eL = ijfeL.w;
    float kL = klhgL.x;
    float lL = klhgL.y;
    float hL = klhgL.z;
    float gL = klhgL.w;
    float oL = zzonL.z;
    float nL = zzonL.w;
    float2 dir = float2(0.0, 0.0);
    float len = 0.0;
    EasuSet(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
    EasuSet(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
    EasuSet(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
    EasuSet(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);
    float2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < (1.0 / 32768.0);
    dirR = PrxLoRsq(dirR);
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= dirR;
    len = len * 0.5;
    len *= len;
    float stretch = (dir.x * dir.x + dir.y * dir.y) * PrxLoRcp(max(abs(dir.x), abs(dir.y)));
    float2 len2 = float2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = PrxLoRcp(lob);
    float3 f = float3(ijfeR.z, ijfeG.z, ijfeB.z);
    float3 g = float3(klhgR.w, klhgG.w, klhgB.w);
    float3 j = float3(ijfeR.y, ijfeG.y, ijfeB.y);
    float3 k = float3(klhgR.x, klhgG.x, klhgB.x);
    float3 min4 = min(min(f, g), min(j, k));
    float3 max4 = max(max(f, g), max(j, k));
    float3 aC = float3(0.0, 0.0, 0.0);
    float aW = 0.0;
    EasuTap(aC, aW, float2(0.0, -1.0) - pp, dir, len2, lob, clp, float3(bczzR.x, bczzG.x, bczzB.x));  // b
    EasuTap(aC, aW, float2(1.0, -1.0) - pp, dir, len2, lob, clp, float3(bczzR.y, bczzG.y, bczzB.y));  // c
    EasuTap(aC, aW, float2(-1.0, 1.0) - pp, dir, len2, lob, clp, float3(ijfeR.x, ijfeG.x, ijfeB.x));  // i
    EasuTap(aC, aW, float2(0.0, 1.0) - pp, dir, len2, lob, clp, j);                                   // j
    EasuTap(aC, aW, float2(0.0, 0.0) - pp, dir, len2, lob, clp, f);                                   // f
    EasuTap(aC, aW, float2(-1.0, 0.0) - pp, dir, len2, lob, clp, float3(ijfeR.w, ijfeG.w, ijfeB.w));  // e
    EasuTap(aC, aW, float2(1.0, 1.0) - pp, dir, len2, lob, clp, k);                                   // k
    EasuTap(aC, aW, float2(2.0, 1.0) - pp, dir, len2, lob, clp, float3(klhgR.y, klhgG.y, klhgB.y));   // l
    EasuTap(aC, aW, float2(2.0, 0.0) - pp, dir, len2, lob, clp, float3(klhgR.z, klhgG.z, klhgB.z));   // h
    EasuTap(aC, aW, float2(1.0, 0.0) - pp, dir, len2, lob, clp, g);                                   // g
    EasuTap(aC, aW, float2(1.0, 2.0) - pp, dir, len2, lob, clp, float3(zzonR.z, zzonG.z, zzonB.z));   // o
    EasuTap(aC, aW, float2(0.0, 2.0) - pp, dir, len2, lob, clp, float3(zzonR.w, zzonG.w, zzonB.w));   // n
    float3 pix = min(max4, max(min4, aC * (1.0 / aW)));
    // The alpha as the plain blit has it (the game's image is opaque).
    float alpha = source.Sample(linearSampler, input.uv).a;
    return float4(pix, alpha);
}
