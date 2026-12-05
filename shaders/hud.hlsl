// The game's HUD in VR (xr/HudLayer.cpp, xr/HudLayout.h): the game's image drawn into the
// HUD's own image, kept only where the HUD is. Premultiplied: the runtime blends with alpha.
//
// Where: layout = 0 (the band) keeps a band along each side of the image, fading towards the
// middle (HudLayout.h BandAlpha); layout = 1 (the parts) keeps the five rectangles of
// HudLayout.h Parts(), each with a soft rim (PartAlpha); the runtime shows each on a quad of
// its own.
//
// What: with the game's UI target from before its UI pass (t1) and from after it (t0, then not
// the presented image: render/HudSplit.h; mask.x = 1), only what the UI pass changed
// (HudLayout.h MaskPixel), so the scene behind the HUD is not shown. Without them (mask.x = 0),
// t0 is the presented image: the whole image there, less its darker pixels with the key.
//
// Straight code for the NVIDIA driver (render/ShaderSet.h): no loops, no indexing, no
// branches and no discard. Selects are made with lerp and step, which never branch.

cbuffer Hud : register(b0) {
    float4 info;  // band, opacity, key (0: off), layout (0 band, 1 parts)
    float4 mask;  // 1 with the copy from before the UI pass (t1), its threshold, 1 to take out a
                  // layer over the whole image (HudLayout.h FitFullLayer), where it draws:
                  // 0 the HUD's quads, 1 the eyes without the quads' parts, 2 the eyes, all
                  // of the image (xr/WorldUi.h EyesMode: the game's prompts in the world)
};
Texture2D<float4> source : register(t0);
Texture2D<float4> beforeUi : register(t1);
SamplerState linearSampler : register(s0);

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

// HudLayout.h PartAlpha with kPartFeather (0.012).
float PartAlpha(float2 uv, float4 rect) {
    float2 inside = min(uv - rect.xy, rect.zw - uv);
    return smoothstep(0.0, 0.012, min(inside.x, inside.y));
}

// A layer over the whole image in the UI pass (HudLayout.h FitFullLayer, the area banner): the
// sums of the 16 probes around the middle, kLayerU x kLayerV.
struct LayerSums {
    float3 x;
    float3 y;
    float3 xx;
    float3 xy;
    float3 yy;
    float cover;
};

void Probe(float2 at, float threshold, inout LayerSums s) {
    float3 x = beforeUi.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 y = source.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 d = abs(y - x);
    s.cover += smoothstep(threshold, 4.0 * threshold, max(d.r, max(d.g, d.b)));
    s.x += x;
    s.y += y;
    s.xx += x * x;
    s.xy += x * y;
    s.yy += y * y;
}

float4 PSMain(VSOut input) : SV_Target {
    float2 uv = input.uv;
    float band = info.x;
    float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
    float feather = band * 0.25;
    float bandAlpha = 1.0 - smoothstep(band - feather, band, edge);

    // HudLayout.h Parts(): bottom left, bottom right, top left, top right, the subtitles.
    float parts = PartAlpha(uv, float4(0.00, 0.70, 0.32, 1.00));
    parts = max(parts, PartAlpha(uv, float4(0.68, 0.70, 1.00, 1.00)));
    parts = max(parts, PartAlpha(uv, float4(0.00, 0.00, 0.32, 0.25)));
    parts = max(parts, PartAlpha(uv, float4(0.68, 0.00, 1.00, 0.25)));
    parts = max(parts, PartAlpha(uv, float4(0.32, 0.80, 0.68, 1.00)));
    float where = lerp(bandAlpha, parts, saturate(info.w));
    // The eyes (xr/WorldUi.h Where): what the quads do not show, or everything without them.
    where = lerp(where, 1.0 - where, saturate(mask.w));
    where = lerp(where, 1.0, saturate(mask.w - 1.0));

    float3 post = source.Sample(linearSampler, uv).rgb;
    float3 pre = beforeUi.Sample(linearSampler, uv).rgb;

    // Without the copy: the key drops darker pixels; with key 0 it keeps everything.
    float key = info.z;
    float bright = max(post.r, max(post.g, post.b));
    float keyed = smoothstep(key, min(key + 0.1, 1.0), bright);
    float keyAlpha = lerp(1.0, keyed, step(0.0001, key));
    float3 keyColor = post * keyAlpha;

    // With it: HudLayout.h MaskPixelLayer. First the layer over the whole image, if any
    // (FitFullLayer): the probes' cover, and the straight line post = gain * pre + offset.
    float threshold = max(mask.y, 0.001);
    LayerSums s;
    s.x = float3(0.0, 0.0, 0.0);
    s.y = s.x;
    s.xx = s.x;
    s.xy = s.x;
    s.yy = s.x;
    s.cover = 0.0;
    Probe(float2(0.38, 0.36), threshold, s);
    Probe(float2(0.46, 0.36), threshold, s);
    Probe(float2(0.54, 0.36), threshold, s);
    Probe(float2(0.62, 0.36), threshold, s);
    Probe(float2(0.38, 0.45), threshold, s);
    Probe(float2(0.46, 0.45), threshold, s);
    Probe(float2(0.54, 0.45), threshold, s);
    Probe(float2(0.62, 0.45), threshold, s);
    Probe(float2(0.38, 0.55), threshold, s);
    Probe(float2(0.46, 0.55), threshold, s);
    Probe(float2(0.54, 0.55), threshold, s);
    Probe(float2(0.62, 0.55), threshold, s);
    Probe(float2(0.38, 0.64), threshold, s);
    Probe(float2(0.46, 0.64), threshold, s);
    Probe(float2(0.54, 0.64), threshold, s);
    Probe(float2(0.62, 0.64), threshold, s);
    float full = smoothstep(0.50, 0.75, s.cover / 16.0) * saturate(mask.z);
    float3 mx = s.x / 16.0;
    float3 my = s.y / 16.0;
    float3 vxx = max(s.xx / 16.0 - mx * mx, 0.0);
    float3 vxy = s.xy / 16.0 - mx * my;
    float3 vyy = max(s.yy / 16.0 - my * my, 0.0);
    float3 told = smoothstep(0.0004, 0.004, vxx);
    float3 gain = clamp(1.0 + told * (vxy / max(vxx, 0.000001) - 1.0), 0.0, 1.5);
    float3 offset = my - gain * mx;
    float3 residual = vyy - 2.0 * gain * vxy + gain * gain * vxx;
    float error = sqrt(max(max(residual.r, max(residual.g, residual.b)), 0.0));
    float fit = 1.0 - smoothstep(threshold, 3.0 * threshold, error);
    float layerKeep = 1.0 - full * (1.0 - fit);
    // LayerPre: the scene under the layer.
    pre = lerp(pre, saturate(gain * pre + offset), full);

    // Then HudLayout.h MaskPixel against it.
    float3 difference = abs(post - pre);
    float changed = max(difference.r, max(difference.g, difference.b));
    float maskAlpha = smoothstep(threshold, 4.0 * threshold, changed);
    float3 maskColor = clamp(post - (1.0 - maskAlpha) * pre, 0.0, maskAlpha);
    // Black UI (letterbox bars, subtitle boxes) is dropped: HudLayout.h DarkOwn, the UI's own
    // colour under the least alpha that explains the change, kDarkUi (0.05) to kDarkUiFull
    // (0.15). Of up and down only one is positive in each channel.
    float3 up = (post - pre) / max(1.0 - pre, 0.0001);
    float3 down = (pre - post) / max(pre, 0.0001);
    float3 need = max(up, down);
    float least = saturate(max(need.r, max(need.g, need.b)));
    float3 own3 = (post - (1.0 - least) * pre) / max(least, 0.0001);
    float own = max(own3.r, max(own3.g, own3.b));
    float keepLight = smoothstep(0.05, 0.15, own);
    maskAlpha = maskAlpha * keepLight * layerKeep;
    maskColor = maskColor * keepLight * layerKeep;

    float useMask = saturate(mask.x);
    float a = lerp(keyAlpha, maskAlpha, useMask);
    float3 color = lerp(keyColor, maskColor, useMask);
    float keep = where * info.y;
    return float4(color * keep, a * keep);
}
