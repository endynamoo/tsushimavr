// The game's HUD in VR (xr/HudLayer.cpp, xr/HudLayout.h): the game's image drawn into the
// HUD's own image, kept only where the HUD is. Premultiplied: the runtime blends with alpha.
//
// Where: layout = 0 (the band) keeps a band along each side of the image, fading towards the
// middle (HudLayout.h BandAlpha); layout = 1 (the parts) keeps the five rectangles of
// HudLayout.h Parts(), each with a soft rim (PartAlpha), and the prompt line (PromptPart) by
// its share; the runtime shows each on a quad of its own. layout = 2 (the single flat quad,
// xr/HudSingle.h) keeps all of it: the `src` rectangle of the game's image drawn over the whole
// target (the quads' pass, and the eyes' draws of a moved rectangle, xr/HudMoves.h; every other
// pass gets 0 0 1 1), and the eyes none of it.
//
// What: with the game's UI target from before its UI pass (t1) and from after it (t0, then not
// the presented image: render/HudSplit.h; mask.x = 1), only what the UI pass changed
// (HudLayout.h MaskPixel), so the scene behind the HUD is not shown. Without them (mask.x = 0),
// t0 is the presented image: the whole image there, less its darker pixels with the key.
//
// Straight code for the NVIDIA driver (render/ShaderSet.h): no loops, no indexing, no
// branches and no discard. Selects are made with lerp and step, which never branch.

cbuffer Hud : register(b0) {
    float4 info;   // band, opacity, key (0: off), layout (0 band, 1 parts)
    float4 mask;   // 1 with the copy from before the UI pass (t1), its threshold, 1 to take out a
                   // wash over the image (HudLayout.h FitWash), where it draws: 0 the HUD's
                   // quads, 1 the eyes without the quads' parts, 2 the eyes, all of the image
                   // (xr/WorldUi.h EyesMode: the game's prompts in the world), 3 the probe:
                   // the seams' sums (HudLayout.h SeamSums) into a 1 x 1 target for the CPU,
                   // 4 the UI's map (HudLayout.h UiMap) into a kMapCols x kMapRows target
    float4 extra;  // x: the prompt line's share (xr/WorldUi.h PromptShare; 0 for the eyes),
                   // y: 1 with the banner's quad (HudLayout.h BannerPart), z: 1 with the
                   // pop-ups' quad (PopupPart); the eyes get them too, to leave them out;
                   // w: HudLayout.h CrossHold's held bits from the CPU (1 the banner, 2 the
                   // pop-ups, 4 a card) plus 8 with the card's own quad (CardPart)
    float4 tint;   // the hit tint guard (render/HudTint.h): its colour, and 1 as long as it
                   // holds a tint up (0 for the eyes, and with no_hud_tint_guard.txt)
    float4 fit;    // x: 1 to keep a see-through grey UI's world off the quads (HudLayout.h
                   // NeutralUi; the quads with the hit tint guard on, 0 for the eyes); yz: the
                   // map's cell size (mask.w 4; else 0); w: 0
    float4 src;    // the rectangle (u0, v0, u1, v1) of the game's image drawn over the target:
                   // vr_ui.txt hud_src with the single quad, a moved rectangle (xr/HudMoves.h)
                   // in its own draw over the eyes, else 0 0 1 1
    float4 compose;  // x: the single quad's composite's height in source heights (xr/HudSingle.h
                     // Compose, ComposeV); else 1 (as it is); yzw: 0
    float4 cutAt;    // the composite's rows where a left-out run starts (unused: 2)
    float4 cutAdd;   // each run's height (unused: 0)
    float4 health;   // game_hud.txt health (xr/HudHealth.h): x 1 on, y the game's image's width over
                     // its height (the bottom rectangles are in widths up from the bottom edge); z
                     // cut_ink, w cut_bar (the single quad's gates, HudHealth.h GateShare; 0: none)
    float4 moveOut;  // xr/HudMoves.h: x 1 in the eyes' own draw, which leaves moveA and moveB out
                     // (each is drawn again at its new place by a draw of its own); y 1 while
                     // moveC is moved: left out of every pass; z 1 in moveC's own draw
    float4 moveA;    // the top band where the game drew it (u0, v0, u1, v1) when it is moved,
                     // else 0 0 0 0
    float4 moveB;    // the pick-ups at the right where the game drew them, when moved, else 0 0 0 0
    float4 moveC;    // a place's name where the game draws it (moveOut y and z)
};
Texture2D<float4> source : register(t0);
Texture2D<float4> beforeUi : register(t1);
SamplerState linearSampler : register(s0);

// HudLayout.h WashProbes(): the middle's kLayerU x kLayerV row by row, then the top, the
// bottom, left and right (kEdgeRowU, kEdgeSideV, kEdgeNear).
#define P0 float2(0.38, 0.36)
#define P1 float2(0.46, 0.36)
#define P2 float2(0.54, 0.36)
#define P3 float2(0.62, 0.36)
#define P4 float2(0.38, 0.45)
#define P5 float2(0.46, 0.45)
#define P6 float2(0.54, 0.45)
#define P7 float2(0.62, 0.45)
#define P8 float2(0.38, 0.55)
#define P9 float2(0.46, 0.55)
#define P10 float2(0.54, 0.55)
#define P11 float2(0.62, 0.55)
#define P12 float2(0.38, 0.64)
#define P13 float2(0.46, 0.64)
#define P14 float2(0.54, 0.64)
#define P15 float2(0.62, 0.64)
#define P16 float2(0.05, 0.015)
#define P17 float2(0.20, 0.015)
#define P18 float2(0.35, 0.015)
#define P19 float2(0.50, 0.015)
#define P20 float2(0.65, 0.015)
#define P21 float2(0.80, 0.015)
#define P22 float2(0.95, 0.015)
#define P23 float2(0.05, 0.985)
#define P24 float2(0.20, 0.985)
#define P25 float2(0.35, 0.985)
#define P26 float2(0.50, 0.985)
#define P27 float2(0.65, 0.985)
#define P28 float2(0.80, 0.985)
#define P29 float2(0.95, 0.985)
#define P30 float2(0.015, 0.30)
#define P31 float2(0.015, 0.45)
#define P32 float2(0.015, 0.60)
#define P33 float2(0.985, 0.30)
#define P34 float2(0.985, 0.45)
#define P35 float2(0.985, 0.60)
#define MID float4(1.0, 0.0, 0.0, 0.0)
#define TOP float4(0.0, 1.0, 0.0, 0.0)
#define LOW float4(0.0, 0.0, 1.0, 0.0)
#define LEFT float4(0.0, 0.0, 0.0, 1.0)
#define NONE float4(0.0, 0.0, 0.0, 0.0)

struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    // The wash (FitWash), the same for every pixel: its colour and full; WashKeep; the 36
    // probes' strengths.
    nointerpolation float4 wash : TEXCOORD1;
    nointerpolation float keep : TEXCOORD2;
    nointerpolation float4 a0 : TEXCOORD3;
    nointerpolation float4 a1 : TEXCOORD4;
    nointerpolation float4 a2 : TEXCOORD5;
    nointerpolation float4 a3 : TEXCOORD6;
    nointerpolation float4 a4 : TEXCOORD7;
    nointerpolation float4 a5 : TEXCOORD8;
    nointerpolation float4 a6 : TEXCOORD9;
    nointerpolation float4 a7 : TEXCOORD10;
    nointerpolation float4 a8 : TEXCOORD11;
    // HudLayout.h Whole(): x the banner, y the pop-ups, z and w the subtitles and the bottom
    // corners: 1 keeps the region on its quad, 0 leaves it in the eyes this frame.
    nointerpolation float4 whole : TEXCOORD12;
    // The seams' sums (x the banner's, y the pop-ups'), for the probe; z: 1 draws the card
    // (CardPart, CardFoot) for its own quad, or leaves it out of the eyes.
    nointerpolation float4 seam : TEXCOORD13;
    // HudLayout.h NoticeSums over the banner's region (x the cover, y the weighted sum), for the
    // probe; z: 1 takes the banner's region out of the quads and the eyes (NoticeHold, held bit
    // 16 from the CPU: a notice that never goes); w: 1 only the stuck card's rows (bit 32).
    nointerpolation float4 notice : TEXCOORD14;
};

// HudLayout.h Seams(): each edge sampled just inside and just outside (kSeamGap).
#define GAP 0.004


// FitWash's sums: where the probes' lines meet, and each group's cover.
struct Sums {
    float3 m0;
    float3 m1;
    float3 m2;
    float3 r;
    float3 prior;
    float weights;
    float4 cover;  // the middle, the top, the bottom, left
    float right;
};

void Gather(float2 at, float threshold, float4 group, float right, inout Sums s) {
    float3 x = beforeUi.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 y = source.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 d = y - x;
    float3 ad = abs(d);
    float c = smoothstep(threshold, 4.0 * threshold, max(ad.r, max(ad.g, ad.b)));
    s.cover += c * group;
    s.right += c * right;
    float dd = dot(d, d);
    s.m0 += float3(dd, 0.0, 0.0) - d.x * d;
    s.m1 += float3(0.0, dd, 0.0) - d.y * d;
    s.m2 += float3(0.0, 0.0, dd) - d.z * d;
    s.r += dd * x - d * dot(d, x);
    s.prior += dd * y;
    s.weights += dd;
}

// A probe's strength along its line to the colour; its distance from the line, if it changed.
float Strength(float2 at, float3 colour, float threshold, inout float2 error) {
    float3 x = beforeUi.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 y = source.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 d = y - x;
    float3 to = colour - x;
    float a = saturate(dot(d, to) / max(dot(to, to), 0.0001));
    float3 e = d - a * to;
    e = e * e;
    float3 ad = abs(d);
    float c = smoothstep(threshold, 4.0 * threshold, max(ad.r, max(ad.g, ad.b)));
    error += float2(c * max(e.r, max(e.g, e.b)), c);
    return a;
}

// The UI's own change at a point (HudLayout.h Whole's changed): how much it got brighter than the
// scene with the wash taken out (the point's own strength along it). Dark UI (letterbox bars,
// subtitle boxes) only darkens: it never counts.
float Changed(float2 at, float t, float3 colour, float full) {
    float3 x = beforeUi.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 y = source.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 to = colour - x;
    float a = saturate(dot(y - x, to) / max(dot(to, to), 0.0001));
    float3 up = y - (x + full * a * to);
    return smoothstep(t, 4.0 * t, max(up.r, max(up.g, up.b)));
}

// Changed on both sides of an edge, at the same place: something crosses it.
float Across(float2 inside, float2 outside, float t, float3 colour, float full) {
    return min(Changed(inside, t, colour, full), Changed(outside, t, colour, full));
}

// Edge8: 8 samples along an edge e (x: 1 at u = e.y, 0 at v = e.y; z: where it starts along it;
// w: the step), from sample i; Edge16: 16 of them. Straight code, no loops (render/ShaderSet.h).
float Edge8(float4 e, float i, float t, float3 colour, float full) {
    float2 along = lerp(float2(1.0, 0.0), float2(0.0, 1.0), e.x);
    float2 at = lerp(float2(e.z, e.y), float2(e.y, e.z), e.x);
    float stride = e.w;
    float2 off = (1.0 - along) * GAP;
    float sum = 0.0;
    sum += Across(at + (0.5 + i) * stride * along - off, at + (0.5 + i) * stride * along + off, t, colour, full);
    sum += Across(at + (1.5 + i) * stride * along - off, at + (1.5 + i) * stride * along + off, t, colour, full);
    sum += Across(at + (2.5 + i) * stride * along - off, at + (2.5 + i) * stride * along + off, t, colour, full);
    sum += Across(at + (3.5 + i) * stride * along - off, at + (3.5 + i) * stride * along + off, t, colour, full);
    sum += Across(at + (4.5 + i) * stride * along - off, at + (4.5 + i) * stride * along + off, t, colour, full);
    sum += Across(at + (5.5 + i) * stride * along - off, at + (5.5 + i) * stride * along + off, t, colour, full);
    sum += Across(at + (6.5 + i) * stride * along - off, at + (6.5 + i) * stride * along + off, t, colour, full);
    sum += Across(at + (7.5 + i) * stride * along - off, at + (7.5 + i) * stride * along + off, t, colour, full);
    return sum;
}

float Edge16(float4 e, float i, float t, float3 colour, float full) {
    return Edge8(e, i, t, colour, full) + Edge8(e, i + 8.0, t, colour, full);
}


// HudLayout.h NoticeWeight: a fixed weight of a point's place.
float NoticeWeight(float2 at) {
    return frac(sin(at.x * 12.9898 + at.y * 78.233) * 43758.5453);
}
// Any change the UI made (brighter or darker), past the fitted wash: the notice's card is an
// opaque grey paper and a dark strip, so Changed (brightening only) saw it or not by what was
// behind it, and its cover jumped with every turn of the head (2026-12-10: notice_max never
// fired in the headset).
float ChangedAny(float2 at, float t, float3 colour, float full) {
    float3 x = beforeUi.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 y = source.SampleLevel(linearSampler, at, 0.0).rgb;
    float3 to = colour - x;
    float a = saturate(dot(y - x, to) / max(dot(to, to), 0.0001));
    float3 d = abs(y - (x + full * a * to));
    return smoothstep(t, 4.0 * t, max(d.r, max(d.g, d.b)));
}
float2 NoticeAt(float2 at, float t, float3 colour, float full) {
    float c = ChangedAny(at, t, colour, full);
    return float2(c, c * NoticeWeight(at));
}
// One row of HudLayout.h NoticePoint's grid (kNoticeGrid 8 over BannerPart u 0.65 to 1.00).
float2 NoticeRow(float v, float t, float3 colour, float full) {
    float2 s = float2(0.0, 0.0);
    s += NoticeAt(float2(0.671875, v), t, colour, full);
    s += NoticeAt(float2(0.715625, v), t, colour, full);
    s += NoticeAt(float2(0.759375, v), t, colour, full);
    s += NoticeAt(float2(0.803125, v), t, colour, full);
    s += NoticeAt(float2(0.846875, v), t, colour, full);
    s += NoticeAt(float2(0.890625, v), t, colour, full);
    s += NoticeAt(float2(0.934375, v), t, colour, full);
    s += NoticeAt(float2(0.978125, v), t, colour, full);
    return s;
}
VSOut VSMain(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    VSOut o;
    o.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    o.uv = uv;  // the target's own: PSMain maps it to the image (src, compose)
    float t = max(mask.y, 0.001);
    Sums s;
    s.m0 = float3(0.0, 0.0, 0.0);
    s.m1 = s.m0;
    s.m2 = s.m0;
    s.r = s.m0;
    s.prior = s.m0;
    s.weights = 0.0;
    s.cover = float4(0.0, 0.0, 0.0, 0.0);
    s.right = 0.0;
    Gather(P0, t, MID, 0.0, s);
    Gather(P1, t, MID, 0.0, s);
    Gather(P2, t, MID, 0.0, s);
    Gather(P3, t, MID, 0.0, s);
    Gather(P4, t, MID, 0.0, s);
    Gather(P5, t, MID, 0.0, s);
    Gather(P6, t, MID, 0.0, s);
    Gather(P7, t, MID, 0.0, s);
    Gather(P8, t, MID, 0.0, s);
    Gather(P9, t, MID, 0.0, s);
    Gather(P10, t, MID, 0.0, s);
    Gather(P11, t, MID, 0.0, s);
    Gather(P12, t, MID, 0.0, s);
    Gather(P13, t, MID, 0.0, s);
    Gather(P14, t, MID, 0.0, s);
    Gather(P15, t, MID, 0.0, s);
    Gather(P16, t, TOP, 0.0, s);
    Gather(P17, t, TOP, 0.0, s);
    Gather(P18, t, TOP, 0.0, s);
    Gather(P19, t, TOP, 0.0, s);
    Gather(P20, t, TOP, 0.0, s);
    Gather(P21, t, TOP, 0.0, s);
    Gather(P22, t, TOP, 0.0, s);
    Gather(P23, t, LOW, 0.0, s);
    Gather(P24, t, LOW, 0.0, s);
    Gather(P25, t, LOW, 0.0, s);
    Gather(P26, t, LOW, 0.0, s);
    Gather(P27, t, LOW, 0.0, s);
    Gather(P28, t, LOW, 0.0, s);
    Gather(P29, t, LOW, 0.0, s);
    Gather(P30, t, LEFT, 0.0, s);
    Gather(P31, t, LEFT, 0.0, s);
    Gather(P32, t, LEFT, 0.0, s);
    Gather(P33, t, NONE, 1.0, s);
    Gather(P34, t, NONE, 1.0, s);
    Gather(P35, t, NONE, 1.0, s);
    // kLayerCover to kLayerCoverFull of any group.
    float4 groups = smoothstep(0.50, 0.75, s.cover / float4(16.0, 7.0, 7.0, 3.0));
    float full = max(max(max(groups.x, groups.y), max(groups.z, groups.w)),
                     smoothstep(0.50, 0.75, s.right / 3.0));
    // kWashRidge, then Solve3 by the rows' cross products.
    float ridge = 0.01 * s.weights + 0.000001;
    float3 prior = s.prior / max(s.weights, 0.000000001) * step(0.000000001, s.weights);
    float3 m0 = s.m0 + float3(ridge, 0.0, 0.0);
    float3 m1 = s.m1 + float3(0.0, ridge, 0.0);
    float3 m2 = s.m2 + float3(0.0, 0.0, ridge);
    float3 r = s.r + ridge * prior;
    float3 c0 = cross(m1, m2);
    float3 c1 = cross(m2, m0);
    float3 c2 = cross(m0, m1);
    float det = dot(m0, c0);
    float solved = step(1e-18, abs(det));
    float3 colour = (c0 * r.x + c1 * r.y + c2 * r.z) / (det + (1.0 - solved));
    colour = saturate(lerp(prior, colour, solved));
    // The guard's colour, measured over the whole image (HudLayout.h FitWash's guardColour).
    float guard = saturate(tint.w);
    colour = lerp(colour, saturate(tint.rgb), guard);
    float2 e = float2(0.0, 0.0);
    o.a0 = float4(Strength(P0, colour, t, e), Strength(P1, colour, t, e),
                  Strength(P2, colour, t, e), Strength(P3, colour, t, e));
    o.a1 = float4(Strength(P4, colour, t, e), Strength(P5, colour, t, e),
                  Strength(P6, colour, t, e), Strength(P7, colour, t, e));
    o.a2 = float4(Strength(P8, colour, t, e), Strength(P9, colour, t, e),
                  Strength(P10, colour, t, e), Strength(P11, colour, t, e));
    o.a3 = float4(Strength(P12, colour, t, e), Strength(P13, colour, t, e),
                  Strength(P14, colour, t, e), Strength(P15, colour, t, e));
    o.a4 = float4(Strength(P16, colour, t, e), Strength(P17, colour, t, e),
                  Strength(P18, colour, t, e), Strength(P19, colour, t, e));
    o.a5 = float4(Strength(P20, colour, t, e), Strength(P21, colour, t, e),
                  Strength(P22, colour, t, e), Strength(P23, colour, t, e));
    o.a6 = float4(Strength(P24, colour, t, e), Strength(P25, colour, t, e),
                  Strength(P26, colour, t, e), Strength(P27, colour, t, e));
    o.a7 = float4(Strength(P28, colour, t, e), Strength(P29, colour, t, e),
                  Strength(P30, colour, t, e), Strength(P31, colour, t, e));
    o.a8 = float4(Strength(P32, colour, t, e), Strength(P33, colour, t, e),
                  Strength(P34, colour, t, e), Strength(P35, colour, t, e));
    float error = sqrt(e.x / max(e.y, 0.000001) * step(0.000001, e.y));
    float fit = 1.0 - smoothstep(t, 3.0 * t, error);
    full = full * saturate(mask.z);
    o.wash = float4(colour, max(full, guard));
    o.keep = 1.0 - full * (1.0 - fit) * (1.0 - guard);  // WashKeep: never empty under the guard
    // HudLayout.h Whole(): only with the split's pair (mask.x), else every region is whole.
    float4 seam = float4(0.0, 0.0, 0.0, 0.0);
    // BANNER_L: 32 samples
    seam.x += Edge16(float4(1.0, 0.650, 0.360, 0.01125), 0.0, t, colour, full);
    seam.x += Edge16(float4(1.0, 0.650, 0.360, 0.01125), 16.0, t, colour, full);
    // POPUP_B: 48 samples
    seam.y += Edge16(float4(0.0, 0.320, 0.320, 0.00750), 0.0, t, colour, full);
    seam.y += Edge16(float4(0.0, 0.320, 0.320, 0.00750), 16.0, t, colour, full);
    seam.y += Edge16(float4(0.0, 0.320, 0.320, 0.00750), 32.0, t, colour, full);
    // POPUP_L: 16 samples
    seam.y += Edge16(float4(1.0, 0.320, 0.140, 0.01125), 0.0, t, colour, full);
    // POPUP_R: 16 samples
    seam.y += Edge16(float4(1.0, 0.680, 0.140, 0.01125), 0.0, t, colour, full);
    // HudLayout.h CrossHold from the CPU (extra.w): held for card_hold after it was last seen, so a
    // card fading in and out does not jump between the eyes and the quads each frame.
    float bits = extra.w;
    // 32: the stuck card (HudLayout.h NoticeIsCard): only its rows (NoticeCardPart).
    float noticeCard = step(31.5, bits);
    bits = bits - 32.0 * noticeCard;
    // 16: a notice that never goes, taken out (HudLayout.h NoticeHold).
    float noticeOff = step(15.5, bits);
    bits = bits - 16.0 * noticeOff;
    float cardQuad = step(7.5, bits);
    bits = bits - 8.0 * cardQuad;
    float heldCard = step(3.5, bits);
    bits = bits - 4.0 * heldCard;
    float heldPopup = step(1.5, bits);
    bits = bits - 2.0 * heldPopup;
    float heldBanner = step(0.5, bits);
    // A card (kCardCrossings of the pop-ups' edges, or both regions crossed) keeps the banner,
    // the subtitles and the bottom corners in the eyes too.
    float on = saturate(mask.x);
    float2 now = step(0.5, seam.xy);
    float2 crossed = max(now, float2(heldBanner, heldPopup)) * on;
    float card = max(max(step(8.0, seam.y), now.x * now.y), heldCard) * on;
    o.whole = float4((1.0 - crossed.x) * (1.0 - card), (1.0 - crossed.y) * (1.0 - card),
                     1.0 - card, 1.0 - card);
    // The card's own quad: the quads' image draws it only as long as the CPU holds it (its quad is
    // there then); the eyes leave it out from the first frame it is seen.
    float eyes = step(0.5, mask.w);
    o.seam = float4(seam.x, seam.y, cardQuad * lerp(heldCard * on, card, eyes), 0.0);
    // HudLayout.h NoticeSums: v 0.36 to 0.72 in kNoticeGrid rows.
    float2 notice = float2(0.0, 0.0);
    notice += NoticeRow(0.3825, t, colour, full);
    notice += NoticeRow(0.4275, t, colour, full);
    notice += NoticeRow(0.4725, t, colour, full);
    notice += NoticeRow(0.5175, t, colour, full);
    notice += NoticeRow(0.5625, t, colour, full);
    notice += NoticeRow(0.6075, t, colour, full);
    notice += NoticeRow(0.6525, t, colour, full);
    notice += NoticeRow(0.6975, t, colour, full);
    o.notice = float4(notice.x, notice.y, noticeOff * on, noticeCard);
    return o;
}

// HudLayout.h PartAlpha with kPartFeather (0.012).
float PartAlpha(float2 uv, float4 rect) {
    float2 inside = min(uv - rect.xy, rect.zw - uv);
    return smoothstep(0.0, 0.012, min(inside.x, inside.y));
}

// xr/HudHealth.h: a rectangle measured up from the image's bottom edge in its widths (u0, from, u1,
// to) as (u0, v0, u1, v1); how far a point is outside a rectangle (negative inside); a keep
// rectangle (fading out over kKeepFeather 0.006 outside it) and a drop rectangle (hard).
float4 Bottom(float4 r, float wh) {
    return float4(r.x, 1.0 - r.w * wh, r.z, 1.0 - r.y * wh);
}
float Outside(float2 uv, float4 rect) {
    float2 d = max(rect.xy - uv, uv - rect.zw);
    return max(d.x, d.y);
}
float KeepIn(float2 uv, float4 rect) {
    return 1.0 - smoothstep(0.0, 0.006, Outside(uv, rect));
}
float DropIn(float2 uv, float4 rect) {
    return 1.0 - step(0.0, Outside(uv, rect));
}

// WashStrength: a probe's strength, weighed by 1 / (d^2 + kWashNear)^2 (v times kWashAspect).
void Weigh(float2 uv, float2 at, float a, inout float2 sum) {
    float2 d = (uv - at) * float2(1.0, 0.5625);
    float close = 1.0 / (dot(d, d) + 0.0025);
    sum += close * close * float2(a, 1.0);
}

float4 PSMain(VSOut input) : SV_Target {
    // The target's point to the game's image: the composite's rows (HudSingle.h ComposeV: each
    // left-out run at or above the row shifts it down by its height), then the source rectangle.
    // Identity for every pass but the single quad's.
    float rows = input.uv.y * compose.x;
    rows += dot(step(cutAt, float4(rows, rows, rows, rows)), cutAdd);
    float2 uv = src.xy + float2(input.uv.x, rows) * (src.zw - src.xy);
    float band = info.x;
    float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
    float feather = band * 0.25;
    float bandAlpha = 1.0 - smoothstep(band - feather, band, edge);

    // HudLayout.h Parts(): bottom left, bottom right, top left, top right, the subtitles; then
    // PromptPart() by its share, BannerPart() and PopupPart() when on.
    float prompt = saturate(extra.x);
    // Each by input.whole (HudLayout.h Whole): a region something crosses stays in the eyes.
    float4 whole = input.whole;
    float parts = PartAlpha(uv, float4(0.00, 0.66, 0.32, 1.00)) * whole.z;
    parts = max(parts, PartAlpha(uv, float4(0.68, 0.72, 1.00, 1.00)) * whole.w);
    parts = max(parts, PartAlpha(uv, float4(0.00, 0.00, 0.32, 0.25)));
    parts = max(parts, PartAlpha(uv, float4(0.68, 0.00, 1.00, 0.25)));
    parts = max(parts, PartAlpha(uv, float4(0.32, 0.80, 0.68, 1.00)) * whole.z * whole.w);
    parts = max(parts, PartAlpha(uv, float4(0.35, 0.55, 0.65, 0.66)) * prompt * (1.0 - input.seam.z));
    parts = max(parts, PartAlpha(uv, float4(0.65, 0.36, 1.00, 0.72)) * saturate(extra.y) * whole.x);
    parts = max(parts, PartAlpha(uv, float4(0.32, 0.14, 0.68, 0.32)) * saturate(extra.z) * whole.y);
    // HudLayout.h CardPart and CardFoot: the card on its own quad (input.seam.z).
    float cardAlpha = max(PartAlpha(uv, float4(0.14, 0.25, 0.86, 0.68)),
                          PartAlpha(uv, float4(0.32, 0.64, 0.68, 0.97)));
    parts = max(parts, cardAlpha * input.seam.z);
    float where = lerp(bandAlpha, parts, saturate(info.w));
    // The single quad (layout 2): all of it.
    where = lerp(where, 1.0, step(1.5, info.w));
    // game_hud.txt health (xr/HudHealth.h kKeep, kDrop): the single quad keeps the health bar, the
    // subtitles and bottom prompts, and the prompt line; the Resolve pips and the stance and
    // tools' corner are dropped from every pass, the eyes too.
    float wh = max(health.y, 0.01);
    float healthOn = step(0.5, health.x);
    // The bar's rectangle (its gate the UI's cover) and the text's (their gate light ink).
    float keepBar = KeepIn(uv, Bottom(float4(0.08, 0.020, 0.45, 0.035), wh));
    float keepText = max(KeepIn(uv, Bottom(float4(0.30, 0.030, 0.70, 0.190), wh)),
                         KeepIn(uv, float4(0.27, 0.55, 0.73, 0.63)));
    float keepH = max(keepBar, keepText);
    float dropH = max(DropIn(uv, Bottom(float4(0.03, 0.036, 0.30, 0.075), wh)),
                      DropIn(uv, Bottom(float4(0.85, 0.010, 1.00, 0.100), wh))) * healthOn;
    where = lerp(where, keepH, healthOn * step(1.5, info.w));
    // The eyes (xr/WorldUi.h Where): what the quads do not show, or everything without them.
    where = lerp(where, 1.0 - where, saturate(mask.w));
    where = lerp(where, 1.0, saturate(mask.w - 1.0));
    where = where * (1.0 - dropH);
    // A place's name lies across the edge of what the quad keeps: it is nowhere but in its own draw.
    where = where * (1.0 - DropIn(uv, moveC) * step(0.5, moveOut.y));
    where = lerp(where, 1.0, step(0.5, moveOut.z));
    // xr/HudMoves.h: the eyes' own draw leaves the moved rectangles out where the game drew them
    // (hard edges, as the drops); their own draws (moveOut.x 0, src the rectangle, the viewport its
    // new place) show them there.
    float movedOut = max(DropIn(uv, moveA), DropIn(uv, moveB)) * step(0.5, moveOut.x);
    where = where * (1.0 - movedOut);

    float3 post = source.Sample(linearSampler, uv).rgb;
    float3 pre = beforeUi.Sample(linearSampler, uv).rgb;

    // Without the copy: the key drops darker pixels; with key 0 it keeps everything.
    float key = info.z;
    float bright = max(post.r, max(post.g, post.b));
    float keyed = smoothstep(key, min(key + 0.1, 1.0), bright);
    float keyAlpha = lerp(1.0, keyed, step(0.0001, key));
    float3 keyColor = post * keyAlpha;

    // With it: HudLayout.h MaskPixelWash. First the scene under the wash, if any (WashPre).
    float2 sum = float2(0.0, 0.0);
    Weigh(uv, P0, input.a0.x, sum);
    Weigh(uv, P1, input.a0.y, sum);
    Weigh(uv, P2, input.a0.z, sum);
    Weigh(uv, P3, input.a0.w, sum);
    Weigh(uv, P4, input.a1.x, sum);
    Weigh(uv, P5, input.a1.y, sum);
    Weigh(uv, P6, input.a1.z, sum);
    Weigh(uv, P7, input.a1.w, sum);
    Weigh(uv, P8, input.a2.x, sum);
    Weigh(uv, P9, input.a2.y, sum);
    Weigh(uv, P10, input.a2.z, sum);
    Weigh(uv, P11, input.a2.w, sum);
    Weigh(uv, P12, input.a3.x, sum);
    Weigh(uv, P13, input.a3.y, sum);
    Weigh(uv, P14, input.a3.z, sum);
    Weigh(uv, P15, input.a3.w, sum);
    Weigh(uv, P16, input.a4.x, sum);
    Weigh(uv, P17, input.a4.y, sum);
    Weigh(uv, P18, input.a4.z, sum);
    Weigh(uv, P19, input.a4.w, sum);
    Weigh(uv, P20, input.a5.x, sum);
    Weigh(uv, P21, input.a5.y, sum);
    Weigh(uv, P22, input.a5.z, sum);
    Weigh(uv, P23, input.a5.w, sum);
    Weigh(uv, P24, input.a6.x, sum);
    Weigh(uv, P25, input.a6.y, sum);
    Weigh(uv, P26, input.a6.z, sum);
    Weigh(uv, P27, input.a6.w, sum);
    Weigh(uv, P28, input.a7.x, sum);
    Weigh(uv, P29, input.a7.y, sum);
    Weigh(uv, P30, input.a7.z, sum);
    Weigh(uv, P31, input.a7.w, sum);
    Weigh(uv, P32, input.a8.x, sum);
    Weigh(uv, P33, input.a8.y, sum);
    Weigh(uv, P34, input.a8.z, sum);
    Weigh(uv, P35, input.a8.w, sum);
    // PixelStrength: the pixel's own, within kWashTolerance (0.25) of the probes'.
    float3 pre0 = pre;
    float3 to = input.wash.rgb - pre;
    float went = dot(post - pre, to) / max(dot(to, to), 0.0001);
    float strength = saturate(clamp(went, sum.x / sum.y - 0.25, sum.x / sum.y + 0.25));
    pre = saturate(pre + input.wash.w * strength * (input.wash.rgb - pre));

    // Then HudLayout.h MaskPixel against it.
    float threshold = max(mask.y, 0.001);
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
    // The hit tint guard: HudLayout.h TintKeep. A change that is a move towards the tint's colour
    // (to), with or without one towards black (the blood), is the low-health vignette: dropped
    // as long as the guard holds. White text and gold icons need a move towards white: they stay.
    float3 moved = post - pre0;
    float3 dark = -pre0;
    float aa = dot(to, to);
    float bb = dot(dark, dark);
    float ab = dot(to, dark);
    float da = dot(moved, to);
    float db = dot(moved, dark);
    float one = max(da / max(aa, 0.0001), 0.0);
    float det = aa * bb - ab * ab;
    float two = (da * bb - db * ab) / max(det, 0.000001);
    float black = (db * aa - da * ab) / max(det, 0.000001);
    float both = step(0.0, two) * step(0.0, black) * step(0.000001, det);
    float towards = lerp(one, two, both);
    float3 left = moved - towards * to - both * black * dark;
    float offShare = length(left) / max(length(moved), 0.001);
    float tinted = (1.0 - smoothstep(0.25, 0.50, offShare)) * smoothstep(0.0, 0.05, towards);
    float tintKeep = 1.0 - tinted * saturate(tint.w);
    // Red kept off the middle quads (bout 266: "still getting the red flash on the VR HUD, the
    // one floating in space"): the banner, the pop-ups, the prompt line and the card show the
    // middle of the image, which only the eyes showed before; the guard above did not hold for
    // that hit (the log: no tint kept). On the quads (mask.w 0) a change that only went up in
    // red (the flash, the vignette) is dropped there; white, grey and gold UI goes up in green
    // too and stays, as does red UI drawn darker over a light card.
    float3 went3 = post - pre;
    float upGb = max(went3.g, went3.b);
    float reddish = smoothstep(0.02, 0.06, went3.r - upGb) * (1.0 - smoothstep(0.02, 0.06, upGb));
    float middle = max(max(PartAlpha(uv, float4(0.65, 0.36, 1.00, 0.72)),
                           PartAlpha(uv, float4(0.32, 0.14, 0.68, 0.32))),
                       max(PartAlpha(uv, float4(0.35, 0.55, 0.65, 0.66)), cardAlpha));
    tintKeep = tintKeep * (1.0 - reddish * middle * (1.0 - step(0.5, mask.w)));
    maskAlpha = maskAlpha * keepLight;
    maskColor = maskColor * keepLight;
    // A see-through grey UI over a coloured world (HudLayout.h FitNeutral, NeutralUi): the hit's
    // red flash is drawn before the UI pass, and a dark panel over it changed enough to be kept
    // whole, with the red world under it. post - pre = s - alpha pre, least squares where pre's
    // channels spread; where it fits, that grey at that alpha (never above the mask's).
    float3 nd = post - pre;
    float nP = pre.r + pre.g + pre.b;
    float nQ = dot(pre, pre);
    float nD = nd.r + nd.g + nd.b;
    float nE = dot(pre, nd);
    float spread = nQ - nP * nP / 3.0;
    float nAlpha = (nD * nP / 3.0 - nE) / max(spread, 0.000001);
    float nS = (nAlpha * nP + nD) / 3.0;
    float3 nLeft = nS - nAlpha * pre - nd;
    float nOff = length(nLeft) / max(length(nd), 0.001);
    float nValid = step(0.02, nAlpha) * step(nAlpha, 1.1) * step(-0.02, nS) *
                   step(nS, nAlpha + 0.02) * step(0.01, spread) * step(0.000001, dot(nd, nd));
    float nWeight = nValid * smoothstep(0.01, 0.04, spread) * (1.0 - smoothstep(0.15, 0.30, nOff)) *
                    saturate(fit.x) * (1.0 - step(0.5, mask.w));
    float nGrey = saturate(nS / max(nAlpha, 0.02));
    float nLeast = min(maskAlpha, saturate(nAlpha));
    maskColor = lerp(maskColor, nGrey * nLeast, nWeight);
    maskAlpha = lerp(maskAlpha, nLeast, nWeight);
    maskAlpha = maskAlpha * input.keep * tintKeep;
    maskColor = maskColor * input.keep * tintKeep;

    float useMask = saturate(mask.x);
    float a = lerp(keyAlpha, maskAlpha, useMask);
    float3 color = lerp(keyColor, maskColor, useMask);
    float keep = where * info.y;
    // Tight cutouts (xr/HudHealth.h GateShare): on the single quad with game_hud.txt health, each keep
    // rectangle keeps only its element's own pixels: the text's where the UI's own colour (own3 at the
    // least alpha) is light in every channel (cut_ink, health.z), the bar's where the UI covers it at
    // least cut_bar (health.w). A greyer, redder or darker world under the UI pass is neither.
    float ownMin = min(own3.r, min(own3.g, own3.b));
    float inkGate = lerp(1.0, smoothstep(health.z, health.z + 0.2, ownMin), step(0.001, health.z));
    float coverGate = lerp(1.0, smoothstep(health.w, health.w + 0.2, least), step(0.001, health.w));
    float gated = saturate(max(keepBar * coverGate, keepText * inkGate) / max(keepH, 0.0001));
    float quadCut = healthOn * step(1.5, info.w) * (1.0 - step(0.5, mask.w)) * step(0.0001, keepH) * useMask;
    keep = keep * lerp(1.0, gated, quadCut);
    // A notice that never goes (HudLayout.h NoticeHold): its region out of the quads and the eyes.
    // The stuck card (w): only its rows, HudLayout.h NoticeCardPart (v 0.50 to 0.72).
    keep = keep * (1.0 - input.notice.z * PartAlpha(uv, float4(0.65, lerp(0.36, 0.50, input.notice.w), 1.00, 0.72)));
    // The probe (mask.w 3): the seams' sums for HudLayout.h CrossHold, in a float target.
    float probe = step(2.5, mask.w);
    float4 result = lerp(float4(color * keep, a * keep), float4(input.seam.x, input.seam.y, input.notice.x, input.notice.y), probe);
    // The UI's map (mask.w 4): HudLayout.h UiMap, each pixel of a kMapCols x kMapRows target the
    // mean of ChangedAny at kMapSub x kMapSub (4 x 4) points in its cell (fit.yz: the cell's size).
    float2 cell = fit.yz;
    float2 corner = uv - 0.5 * cell;
    float t = max(mask.y, 0.001);
    float3 wc = input.wash.rgb;
    float wf = input.wash.w;
    float lit = 0.0;
    lit += ChangedAny(corner + float2(0.125, 0.125) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.375, 0.125) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.625, 0.125) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.875, 0.125) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.125, 0.375) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.375, 0.375) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.625, 0.375) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.875, 0.375) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.125, 0.625) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.375, 0.625) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.625, 0.625) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.875, 0.625) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.125, 0.875) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.375, 0.875) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.625, 0.875) * cell, t, wc, wf);
    lit += ChangedAny(corner + float2(0.875, 0.875) * cell, t, wc, wf);
    float map = step(3.5, mask.w);
    return lerp(result, float4(lit / 16.0, 0.0, 0.0, 1.0), map);
}
