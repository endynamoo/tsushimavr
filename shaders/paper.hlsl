// Gofu's paper talismans (render/Paper.cpp, render/PaperMath.h): one sheet a draw, a curved strip of
// paper with the letter in ink, a red seal, a faint light round it, and the burn from its foot up.
//
// Straight code, as flame.hlsl: no loops, no dynamic indexing, no discard (a tester's NVIDIA driver
// overflowed its compiler's stack on those).
//
// A sheet of paper in the world (docs/JUTSU-FX.md): its curl and flutter shade it (its normal worked
// out from the same bend the vertices take: a face turned from the eye is darker, its edge-on parts
// darkest), and seen from behind it is the back of a sheet: the ink shows through faintly, mirrored,
// the paper a little warmer with the light through it.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 center;  // clip x, y, w of the middle (PaperMath.h Item::at)
    float4 right;   // what u adds
    float4 up;      // what v adds
    float4 bow;     // what the bend adds
    float4 look;    // alpha, burn, seed, its width over its height
    float4 info;    // the time (s), the target's power (2.2 sRGB, else 1), how bright, the letter there (1)
    float4 depth;   // render/GameDepth.h Params: cm = x / (d * y + z); w the bias (cm), 1e30 not known
    float4 target;  // 1 / width, 1 / height, the depth read this many pixels back (a made frame)
    float4 view;    // the image's tan of its half-width and half-height (clip x, y to cm: times w and these)
};
ByteAddressBuffer letter : register(t0);  // 128 x 128 bytes: 0 paper .. 255 ink
Texture2D<float> gameDepth : register(t1);
SamplerState pointClamp : register(s0);

// How far past its edges the light round it goes, in halves of its width.
static const float kHalo = 0.9;

struct VSOut {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;  // on the sheet: -1 .. 1 across and up, past that its light
    float cm : TEXCOORD1;   // ahead of the eye
    float3 du : TEXCOORD2;  // the sheet's way across here (cm: right, up, ahead)
    float3 dv : TEXCOORD3;  // its way up here
    float3 at : TEXCOORD4;  // the place (cm: right, up, ahead)
};

VSOut VSMain(uint id : SV_VertexID) {
    // A strip of 12 rows from its foot to its top.
    float u = PICK((id & 1u) != 0u, 1.0, -1.0) * (1.0 + kHalo);
    float v = (float(id >> 1) / 12.0 * 2.0 - 1.0) * (1.0 + kHalo * look.w);
    float s = look.z * 6.2831853;
    // It curls: its ends toward its face; a slow flutter runs up it, its foot loosest.
    float wave = info.x * 2.6 + s - v * 2.2;
    float flutter = 0.45 * (0.65 - 0.35 * v) * sin(wave);
    float3 p = center.xyz + u * right.xyz + v * up.xyz + (v * v - 0.33 + flutter + 0.12 * u * flutter) * bow.xyz;
    // Its two ways along the surface (the derivatives of p in u and v), for its normal.
    float dflutter = 0.45 * (-0.35 * sin(wave) - 2.2 * (0.65 - 0.35 * v) * cos(wave));
    float3 toCm = float3(view.x, view.y, 1.0);
    VSOut o;
    o.du = (right.xyz + 0.12 * flutter * bow.xyz) * toCm;
    o.dv = (up.xyz + (2.0 * v + dflutter * (1.0 + 0.12 * u)) * bow.xyz) * toCm;
    o.at = p * toCm;
    // Clipped 5 cm ahead of the eye (PaperMath.h kNearCm).
    o.position = float4(p.x, p.y, p.z - 5.0, p.z);
    o.uv = float2(u, v);
    o.cm = p.z;
    return o;
}

float Hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
float Noise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = Hash(i);
    float b = Hash(i + float2(1.0, 0.0));
    float c = Hash(i + float2(0.0, 1.0));
    float d = Hash(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float Texel(int2 at) {
    int2 p = clamp(at, int2(0, 0), int2(127, 127));
    uint byteAt = uint(p.y * 128 + p.x);
    return float((letter.Load(byteAt & ~3u) >> ((byteAt & 3u) * 8u)) & 0xFFu) / 255.0;
}
// The letter at `q` (0..1 from its left top), mixed over the four texels round it.
float Letter(float2 q) {
    float2 t = q * 128.0 - 0.5;
    int2 i = int2(floor(t));
    float2 f = t - floor(t);
    float ink = lerp(lerp(Texel(i), Texel(i + int2(1, 0)), f.x),
                     lerp(Texel(i + int2(0, 1)), Texel(i + int2(1, 1)), f.x), f.y);
    float inside = step(0.0, q.x) * step(q.x, 1.0) * step(0.0, q.y) * step(q.y, 1.0);
    return ink * inside;
}
// 1 inside |x| < half, even over one pixel `px`.
float Inside(float x, float halfSize, float px) { return saturate((halfSize - abs(x)) / max(px, 1.0e-5) + 0.5); }

float4 PSMain(VSOut i) : SV_TARGET {
    // In halves of its width, both ways (so round things are round), its middle 0.
    float tall = 1.0 / max(look.w, 0.01);
    float2 p = float2(i.uv.x, i.uv.y * tall);
    float2 px = fwidth(p);
    float seed = look.z * 57.0;
    float burn = saturate(look.y);

    // The sheet: rough edges, a little uneven.
    float rough = 0.05 * (Noise(p * 9.0 + seed) - 0.5);
    float sheet = Inside(p.x, 0.97 + rough, px.x) * Inside(p.y, tall * 0.99 + rough, px.y);
    float fibre = 0.6 * Noise(float2(p.x * 26.0 + seed, p.y * 5.0)) + 0.4 * Noise(p * 14.0 - seed);
    float3 colour = float3(0.93, 0.87, 0.72) * (0.90 + 0.13 * fibre);
    // Older toward its edges.
    float rim = max(abs(p.x), abs(p.y) - tall + 1.0);
    colour *= lerp(1.0, 0.80, smoothstep(0.75, 1.0, rim));

    // The ink: the letter as wide as the sheet lets it be, a little above its middle; dry where the
    // brush ran out. A thin line of ink above and below, as on a shrine's ofuda.
    // Four looks spread over the pixel, so a far or slanted letter is even, not broken.
    float2 q = float2(0.5 + 0.5 * p.x / 0.90, 0.5 - 0.5 * (p.y - 0.42) / 0.90);
    float2 dx = ddx(q), dy = ddy(q);
    float drawn = 0.25 * (Letter(q + 0.125 * dx + 0.375 * dy) + Letter(q - 0.125 * dx - 0.375 * dy) +
                          Letter(q + 0.375 * dx - 0.125 * dy) + Letter(q - 0.375 * dx + 0.125 * dy));
    float dry = 0.90 + 0.10 * smoothstep(0.25, 0.6, Noise(float2(p.x * 22.0 + seed, p.y * 4.0)));
    // Sharpened only as far as its texels are larger than the pixel.
    float texels = max(length(dx), length(dy)) * 128.0;
    float soft = clamp(0.25 * texels + 0.15, 0.2, 0.5);
    float ink = smoothstep(0.5 - soft, 0.5 + soft, drawn) * dry * info.w;
    float lines = Inside(p.x, 0.62, px.x) *
                  (Inside(p.y - (tall - 0.42), 0.035, px.y) + Inside(p.y - (tall - 0.60), 0.035, px.y));
    ink = max(ink, saturate(lines) * 0.85);
    colour = lerp(colour, float3(0.055, 0.045, 0.05), saturate(ink));
    // The seal: a vermilion square at its foot, cut by its own lines.
    float2 m = p - float2(0.0, -tall + 0.92);
    float box = Inside(m.x, 0.40, px.x) * Inside(m.y, 0.40, px.y);
    float cut = Inside(m.x, 0.30, px.x) * Inside(m.y, 0.30, px.y) *
                (1.0 - saturate(Inside(m.x, 0.045, px.x) + Inside(m.y - 0.13, 0.04, px.y) + Inside(m.y + 0.13, 0.04, px.y)));
    float seal = box * (1.0 - cut) * (0.75 + 0.25 * fibre);
    colour = lerp(colour, float3(0.74, 0.11, 0.06), saturate(seal) * 0.92);
    // Its face against the eye: across x up points away from the eye on the side that reads. From
    // behind, the ink and the seal show through faintly (the paper's colour over them again).
    float3 normal = normalize(cross(i.du, i.dv));
    float toward = dot(normal, normalize(i.at));
    float reads = step(0.0, toward);
    float3 back = float3(0.93, 0.87, 0.72) * (0.90 + 0.13 * fibre) * float3(1.0, 0.95, 0.85);
    colour = lerp(lerp(back, colour, 0.28), colour, reads);
    // Shaded by its turn from the eye: full facing it, darker toward edge-on (the curl reads).
    colour *= lerp(0.55, 1.0, pow(saturate(abs(toward)), 0.6)) * lerp(0.88, 1.0, reads);
    colour *= max(info.z, 0.0);

    // The burn: a front climbs from its foot, ragged; behind it nothing, at it embers, ahead of it
    // the paper browned and black.
    float up01 = (p.y + tall) / (2.0 * tall);
    float ragged = 0.16 * (Noise(p * 3.5 + seed) - 0.5) + 0.07 * (Noise(p * 11.0 - seed) - 0.5);
    float front = burn * 1.35 - 0.12;
    float ahead = up01 + ragged - front;
    float burning = step(1.0e-4, burn);
    float left = lerp(1.0, smoothstep(0.0, 0.012, ahead), burning);
    float char01 = burning * (1.0 - smoothstep(0.01, 0.16, ahead));
    float ember = burning * exp(-ahead * ahead / 0.0009) * saturate(1.15 - burn);
    colour *= lerp(float3(1.0, 1.0, 1.0), float3(0.10, 0.06, 0.04), char01);
    // It flares white-gold as the blow lands.
    float flare = burning * exp(-burn * 14.0);

    // The light round it: cream, faint, gone with the paper.
    float2 over = max(abs(p) - float2(0.95, tall * 0.97), 0.0);
    float halo = exp(-dot(over, over) * 14.0) * (1.0 - sheet) * left;
    float breathe = 0.85 + 0.15 * sin(info.x * 1.7 + seed);
    float3 light = float3(1.0, 0.86, 0.55) * halo * (0.10 * breathe * (1.0 - burn) + 0.55 * flare) * info.z;
    light += float3(1.6, 0.55, 0.10) * ember * sheet;
    colour += float3(1.0, 0.85, 0.55) * 0.9 * flare;

    // The game's own surfaces in front of it (the onryo's hands and blade, a wall) hide it, softly.
    float2 uv = (i.position.xy - target.zw) * target.xy;
    float cm = depth.x / max(gameDepth.SampleLevel(pointClamp, uv, 0.0) * depth.y + depth.z, 1.0e-6);
    float seen = PICK(depth.w < 1.0e29, saturate((cm + depth.w - i.cm) / 2.0 + 0.5), 1.0);

    float alpha = saturate(look.x) * seen;
    float cover = sheet * left * alpha;
    float3 shown = pow(saturate(colour), info.y) * cover + pow(saturate(light * alpha), info.y);
    return float4(shown, cover);
}
