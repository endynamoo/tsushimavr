// Offline checks for hud.txt snapshot (src/xr/HudSnapMath.h, src/render/PngWrite.h): the words,
// the projection of quads into the eye's frame, the coverage and cut edges, the preview, the
// pixel formats, and the PNG writer (inflated again here and compared byte for byte).
//
//   build\bin\hud_snapshot_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "render/PngWrite.h"
#include "xr/HudSnapMath.h"

using namespace tsv;
using namespace tsv::hudsnap;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

void Near(const char* name, float actual, float expected, float tolerance = 1.0e-3f) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.5f expected=%.5f\n", name, actual, expected);
    }
}

// --- a small inflate (stored and fixed-Huffman blocks only: what PngWrite makes) ---------------
struct BitReader {
    const uint8_t* data;
    size_t size;
    size_t pos = 0;
    int bit = 0;
    bool bad = false;
    uint32_t Bits(int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; ++i) {
            if (pos >= size) {
                bad = true;
                return 0;
            }
            v |= ((data[pos] >> bit) & 1u) << i;
            if (++bit == 8) {
                bit = 0;
                ++pos;
            }
        }
        return v;
    }
    uint32_t Huff(int n) {  // n bits, most significant first
        uint32_t v = 0;
        for (int i = 0; i < n; ++i) v = (v << 1) | Bits(1);
        return v;
    }
};

int FixedLiteral(BitReader& r) {
    uint32_t code = r.Huff(7);
    if (code <= 0x17) return 256 + static_cast<int>(code);
    code = (code << 1) | r.Bits(1);
    if (code >= 0x30 && code <= 0xBF) return static_cast<int>(code - 0x30);
    if (code >= 0xC0 && code <= 0xC7) return 280 + static_cast<int>(code - 0xC0);
    code = (code << 1) | r.Bits(1);
    if (code >= 0x190 && code <= 0x1FF) return 144 + static_cast<int>(code - 0x190);
    return -1;
}

bool Inflate(const std::vector<uint8_t>& z, std::vector<uint8_t>* out) {
    if (z.size() < 6 || z[0] != 0x78 || ((z[0] << 8) | z[1]) % 31 != 0) return false;
    BitReader r{z.data() + 2, z.size() - 6};
    bool last = false;
    while (!last) {
        last = r.Bits(1) != 0;
        const uint32_t type = r.Bits(2);
        if (type == 0) {
            if (r.bit) {
                r.bit = 0;
                ++r.pos;
            }
            if (r.pos + 4 > r.size) return false;
            const uint16_t len = static_cast<uint16_t>(r.data[r.pos] | (r.data[r.pos + 1] << 8));
            r.pos += 4;
            if (r.pos + len > r.size) return false;
            out->insert(out->end(), r.data + r.pos, r.data + r.pos + len);
            r.pos += len;
        } else if (type == 1) {
            for (;;) {
                const int sym = FixedLiteral(r);
                if (sym < 0 || r.bad) return false;
                if (sym < 256) {
                    out->push_back(static_cast<uint8_t>(sym));
                    continue;
                }
                if (sym == 256) break;
                const int lc = sym - 257;
                if (lc > 28) return false;
                const int length = png::kLengthBase[lc] + static_cast<int>(r.Bits(png::kLengthExtra[lc]));
                const uint32_t dc = r.Huff(5);
                if (dc > 29) return false;
                const size_t dist = png::kDistBase[dc] + r.Bits(png::kDistExtra[dc]);
                if (dist > out->size()) return false;
                const size_t from = out->size() - dist;
                for (int k = 0; k < length; ++k) out->push_back((*out)[from + k]);
            }
        } else {
            return false;
        }
        if (r.bad) return false;
    }
    const uint32_t adler = png::Adler32(out->data(), out->size());
    const uint8_t* t = z.data() + z.size() - 4;
    return adler == ((static_cast<uint32_t>(t[0]) << 24) | (t[1] << 16) | (t[2] << 8) | t[3]);
}

uint32_t Be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

// A PNG back to RGBA (8-bit RGBA, one or more IDATs); false on any fault.
bool DecodePng(const std::vector<uint8_t>& file, uint32_t* w, uint32_t* h, std::vector<uint8_t>* rgba) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (file.size() < 8 || std::memcmp(file.data(), sig, 8) != 0) return false;
    size_t at = 8;
    std::vector<uint8_t> idat;
    bool end = false;
    while (at + 12 <= file.size() && !end) {
        const uint32_t len = Be32(&file[at]);
        if (at + 12 + len > file.size()) return false;
        const uint8_t* type = &file[at + 4];
        if (png::Crc32(type, len + 4) != Be32(&file[at + 8 + len])) return false;
        if (!std::memcmp(type, "IHDR", 4)) {
            *w = Be32(type + 4);
            *h = Be32(type + 8);
            if (type[12] != 8 || type[13] != 6) return false;
        } else if (!std::memcmp(type, "IDAT", 4)) {
            idat.insert(idat.end(), type + 4, type + 4 + len);
        } else if (!std::memcmp(type, "IEND", 4)) {
            end = true;
        }
        at += 12 + len;
    }
    std::vector<uint8_t> raw;
    if (!end || !Inflate(idat, &raw)) return false;
    const size_t row = static_cast<size_t>(*w) * 4;
    if (raw.size() != (row + 1) * *h) return false;
    rgba->assign(row * *h, 0);
    for (uint32_t y = 0; y < *h; ++y) {
        const uint8_t f = raw[(row + 1) * y];
        const uint8_t* in = &raw[(row + 1) * y + 1];
        uint8_t* cur = &(*rgba)[row * y];
        const uint8_t* up = y ? &(*rgba)[row * (y - 1)] : nullptr;
        for (size_t x = 0; x < row; ++x) {
            const int a = x >= 4 ? cur[x - 4] : 0;
            const int b = up ? up[x] : 0;
            const int c = (up && x >= 4) ? up[x - 4] : 0;
            int p = 0;
            switch (f) {
                case 0: break;
                case 1: p = a; break;
                case 2: p = b; break;
                case 3: p = (a + b) >> 1; break;
                case 4: p = png::Paeth(a, b, c); break;
                default: return false;
            }
            cur[x] = static_cast<uint8_t>(in[x] + p);
        }
    }
    return true;
}

void TestPng() {
    const char* digits = "123456789";
    Check("crc32 of 123456789", png::Crc32(reinterpret_cast<const uint8_t*>(digits), 9) == 0xCBF43926u);
    const char* wiki = "Wikipedia";
    Check("adler32 of Wikipedia", png::Adler32(reinterpret_cast<const uint8_t*>(wiki), 9) == 0x11E60398u);

    // zlib round trips: empty, noise, long runs, a repeating pattern longer than the window
    uint32_t seed = 12345;
    const auto rnd = [&] {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<uint8_t>(seed >> 24);
    };
    std::vector<std::vector<uint8_t>> inputs(4);
    for (int i = 0; i < 5000; ++i) inputs[1].push_back(rnd());
    inputs[2].assign(100000, 7);
    for (int i = 0; i < 120000; ++i) inputs[3].push_back(static_cast<uint8_t>((i * 7) % 251 ^ (i / 40000)));
    for (size_t k = 0; k < inputs.size(); ++k) {
        const std::vector<uint8_t> z = png::Zlib(inputs[k].data(), inputs[k].size());
        std::vector<uint8_t> back;
        char name[64];
        std::snprintf(name, sizeof(name), "zlib round trip %zu", k);
        Check(name, Inflate(z, &back) && back == inputs[k]);
    }
    Check("zlib packs a run small", png::Zlib(inputs[2].data(), inputs[2].size()).size() < 2000);

    // A PNG: a gradient with see-through parts and noise, odd size
    const uint32_t w = 37, h = 23;
    std::vector<uint8_t> image(static_cast<size_t>(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* p = &image[(static_cast<size_t>(y) * w + x) * 4];
            p[0] = static_cast<uint8_t>(x * 7);
            p[1] = static_cast<uint8_t>(y * 11);
            p[2] = (x + y) % 5 == 0 ? rnd() : 40;
            p[3] = x < 10 ? 0 : static_cast<uint8_t>(x * 6);
        }
    }
    const std::vector<uint8_t> file = png::Encode(image.data(), w, h, static_cast<size_t>(w) * 4);
    uint32_t dw = 0, dh = 0;
    std::vector<uint8_t> back;
    Check("png decodes", DecodePng(file, &dw, &dh, &back));
    Check("png size", dw == w && dh == h);
    Check("png pixels", back == image);

    // with a stride wider than the row
    std::vector<uint8_t> padded(static_cast<size_t>(w * 4 + 12) * h, 0xEE);
    for (uint32_t y = 0; y < h; ++y) std::memcpy(&padded[(w * 4 + 12) * y], &image[w * 4 * y], w * 4);
    const std::vector<uint8_t> file2 = png::Encode(padded.data(), w, h, w * 4 + 12);
    Check("png with a stride", DecodePng(file2, &dw, &dh, &back) && back == image);

    // a mostly see-through HUD-sized image stays small
    std::vector<uint8_t> clear(static_cast<size_t>(1600) * 1714 * 4, 0);
    for (int i = 0; i < 2000; ++i) clear[(static_cast<size_t>(800) * 1600 + i) * 4 + 3] = 255;
    const std::vector<uint8_t> small = png::Encode(clear.data(), 1600, 1714, 1600 * 4);
    Check("a clear HUD image packs under 200 KB", small.size() < 200000);
}

void TestParse() {
    Config c = Parse("");
    Check("no words: off", !c.on && !c.now && !c.any());
    c = Parse("distance 1.2\nsnapshot\n");
    Check("snapshot: on", c.on && !c.now);
    Near("snapshot: every 10 s", c.every, 10.0f);
    Check("snapshot: keep 50", c.keep == 50);
    c = Parse("SNAPSHOT = 3\r\nsnapshot_keep 7\r\n");
    Check("snapshot 3: on", c.on);
    Near("snapshot 3: every 3 s", c.every, 3.0f);
    Check("snapshot_keep 7", c.keep == 7);
    c = Parse("snapshot 0.2\nsnapshot_keep 1\n");
    Near("snapshot 0.2: at least 1 s", c.every, 1.0f);
    Check("snapshot_keep 1: at least 3", c.keep == 3);
    c = Parse("snapshot 0\n");
    Check("snapshot 0: off", !c.on);
    c = Parse("# snapshot\n; snapshot_now\nsize 40 # snapshot\n");
    Check("comments: nothing", !c.any());
    c = Parse("snapshot_now\n");
    Check("snapshot_now alone", c.now && !c.on && c.any());
    c = Parse("snapshot\nsnapshot_dir \"D:/Snaps Here/hud\"\n");
    Check("snapshot_dir quoted, case kept", c.dir == "D:/Snaps Here/hud");
    c = Parse("snapshotx\nsnap\n");
    Check("other words: off", !c.any());

    const std::wstring game = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost\\";
    Check("inside: the game folder itself", Inside(L"c:/program files (x86)/steam/steamapps/common/ghost", game));
    Check("inside: below it", Inside(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost\\snaps", game));
    Check("inside: a sibling with the same start is not", !Inside(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost2", game));
    Check("inside: elsewhere is not", !Inside(L"C:\\Apps\\tsushimavr-recordings\\hud_snaps", game));
    Check("excess", Excess(53, 50) == 3 && Excess(50, 50) == 0 && Excess(2, 50) == 0);
}

Eye StraightEye(float halfDeg = 45.0f) {
    Eye e;
    const float a = halfDeg * 0.0174532925f;
    e.fov = {-a, a, a, -a};
    return e;
}

void YawQuat(float deg, float q[4]) {
    const float h = deg * 0.0174532925f * 0.5f;
    q[0] = 0.0f;
    q[1] = std::sin(h);
    q[2] = 0.0f;
    q[3] = std::cos(h);
}

void TestProjection() {
    Eye e = StraightEye();
    float u = 0, v = 0;
    const float ahead[3] = {0, 0, -1};
    Check("ahead projects", Project(e, ahead, &u, &v));
    Near("ahead u", u, 0.5f);
    Near("ahead v", v, 0.5f);
    const float right[3] = {1, 0, -1};
    Project(e, right, &u, &v);
    Near("45 deg right: u 1", u, 1.0f);
    const float up[3] = {0, 1, -1};
    Project(e, up, &u, &v);
    Near("45 deg up: v 0", v, 0.0f);
    const float behind[3] = {0, 0, 1};
    Check("behind: no projection", !Project(e, behind, &u, &v));

    // an asymmetric fov (a real headset's left eye) and a turned, moved eye: Ray and Project agree
    e.fov = {-0.95f, 0.75f, 0.85f, -0.95f};
    YawQuat(90.0f, e.pose.q);  // looks down -X
    e.pose.p[0] = 2.0f;
    e.pose.p[1] = 1.6f;
    e.pose.p[2] = -3.0f;
    const float forward[3] = {1.0f, 1.6f, -3.0f};
    Project(e, forward, &u, &v);
    const float l = std::tan(-0.95f), r = std::tan(0.75f), t = std::tan(0.85f), d = std::tan(-0.95f);
    Near("turned eye: forward u", u, (0.0f - l) / (r - l));
    Near("turned eye: forward v", v, (t - 0.0f) / (t - d));
    for (float su = 0.1f; su < 1.0f; su += 0.2f) {
        for (float sv = 0.05f; sv < 1.0f; sv += 0.3f) {
            float dir[3];
            Ray(e, su, sv, dir);
            const float p[3] = {e.pose.p[0] + 3 * dir[0], e.pose.p[1] + 3 * dir[1], e.pose.p[2] + 3 * dir[2]};
            float pu = 0, pv = 0;
            Project(e, p, &pu, &pv);
            Near("ray then project: u", pu, su);
            Near("ray then project: v", pv, sv);
        }
    }

    // a quad 2 m ahead, 2 x 1 m
    Eye s = StraightEye();
    Quad q;
    q.pose.p[2] = -2.0f;
    q.width = 2.0f;
    q.height = 1.0f;
    float qu = 0, qv = 0;
    const float dirCentre[3] = {0, 0, -1};
    Check("hit: centre", Hit(q, s.pose.p, dirCentre, &qu, &qv));
    Near("hit: centre qu", qu, 0.5f);
    Near("hit: centre qv", qv, 0.5f);
    const float dirCorner[3] = {0.5f, 0.25f, -2.0f};
    Check("hit: up right", Hit(q, s.pose.p, dirCorner, &qu, &qv));
    Near("hit: up right qu", qu, 0.75f);
    Near("hit: up right qv (row 0 at the top)", qv, 0.25f);
    const float dirMiss[3] = {2.0f, 0.0f, -2.0f};
    Check("hit: beside it misses", !Hit(q, s.pose.p, dirMiss, &qu, &qv));
    const float dirBack[3] = {0, 0, 1};
    Check("hit: behind misses", !Hit(q, s.pose.p, dirBack, &qu, &qv));
    float world[3];
    QuadPoint(q, 1.0f, 0.0f, world);
    Near("quad point: top right x", world[0], 1.0f);
    Near("quad point: top right y", world[1], 0.5f);

    // coverage: wholly inside (2 x 1 m at 2 m inside a 90-degree frame)
    Coverage c = Cover(s, q);
    Near("cover: inside: all", c.visible, 1.0f);
    Check("cover: inside: no cut", !c.cut() && !c.behind);
    Near("cover: inside: yaw 0", c.yawDeg, 0.0f, 0.01f);
    Near("cover: span 2 atan(0.5)", c.spanDeg, 2.0f * std::atan(0.5f) * 57.2957795f, 0.05f);
    // moved right so its right half leaves the frame (the frame ends at x = 2 at 2 m)
    q.pose.p[0] = 2.0f;
    c = Cover(s, q);
    Check("cover: right: cut right only", c.cutRight && !c.cutLeft && !c.cutTop && !c.cutBottom);
    Near("cover: right: half in view", c.visible, 0.5f, 0.03f);
    Near("cover: right: yaw 45", c.yawDeg, 45.0f, 0.01f);
    // too tall: cut top and bottom
    q.pose.p[0] = 0.0f;
    q.height = 6.0f;
    c = Cover(s, q);
    Check("cover: tall: cut top and bottom", c.cutTop && c.cutBottom && !c.cutLeft && !c.cutRight);
    // behind the eye
    q.height = 1.0f;
    q.pose.p[2] = 2.0f;
    c = Cover(s, q);
    Check("cover: behind: none in view", c.visible == 0.0f && c.behind);
    // a quad below, tilted up toward the eye (pitch about X)
    q.pose.p[2] = -1.0f;
    q.pose.p[1] = -0.5f;
    c = Cover(s, q);
    Near("cover: below: pitch", c.pitchDeg, -std::atan(0.5f) * 57.2957795f, 0.05f);
}

void TestCompose() {
    Eye e = StraightEye();
    Image hud;
    hud.width = 8;
    hud.height = 4;
    hud.rgba.assign(8 * 4 * 4, 0);
    for (int i = 0; i < 8 * 4; ++i) {
        hud.rgba[i * 4 + 0] = 255;  // red, opaque (premultiplied = straight at alpha 1)
        hud.rgba[i * 4 + 3] = 255;
    }
    // the left half of the HUD image's rect is see-through
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) std::memset(&hud.rgba[(y * 8 + x) * 4], 0, 4);
    Quad q;
    q.pose.p[2] = -2.0f;
    q.width = 2.0f;
    q.height = 1.0f;
    q.hud = true;
    q.rectW = 8;
    q.rectH = 4;
    Image out = ComposeEye(e, &q, 1, &hud, 200);
    Check("compose: square fov, square image", out.width == 200 && out.height == 200);
    const auto at = [&](uint32_t x, uint32_t y) { return &out.rgba[(static_cast<size_t>(y) * out.width + x) * 4]; };
    // (u 0.625, v 0.5) is in the right half of the quad: red
    const uint8_t* p = at(125, 100);
    Check("compose: the HUD's pixels where the quad is", p[0] == 255 && p[1] == 0 && p[2] == 0);
    // (u 0.375) is in its see-through half: the grid's grey shows
    p = at(75, 103);
    Check("compose: see-through shows the frame", p[0] == p[1] && p[1] == p[2] && p[0] < 120);
    // outside the quad: the grid's grey
    p = at(5, 5);
    Check("compose: outside the quad", p[0] == p[1] && p[1] == p[2]);
    // the outline (green, quad 0) at the quad's left edge: u = 0.25
    bool outline = false;
    for (uint32_t x = 47; x <= 52; ++x) {
        p = at(x, 100);
        if (p[0] == QuadColour(0).r && p[1] == QuadColour(0).g && p[2] == QuadColour(0).b) outline = true;
    }
    Check("compose: the outline at the left edge", outline);
    bool noRed = true;
    for (uint32_t y = 0; y < out.height; ++y) {
        p = at(out.width - 1, y);
        if (p[0] == 255 && p[1] == 30) noRed = false;
    }
    Check("compose: no cut mark while inside", noRed);
    // moved right past the frame: red marks on the right border
    q.pose.p[0] = 2.0f;
    out = ComposeEye(e, &q, 1, &hud, 200);
    bool red = false;
    for (uint32_t y = 0; y < out.height; ++y) {
        p = at(out.width - 1, y);
        if (p[0] == 255 && p[1] == 30 && p[2] == 30) red = true;
    }
    Check("compose: a cut mark on the right border", red);
    // shown to the right eye only: left eye's preview has no outline
    q.pose.p[0] = 0.0f;
    q.eyeOnly = 1;
    out = ComposeEye(e, &q, 1, &hud, 200, 0);
    p = at(125, 100);
    Check("compose: a right-eye quad is not in the left eye", !(p[0] == 255 && p[1] == 0));
    // a taller fov makes a taller image
    Eye tall = StraightEye();
    tall.fov.up = 0.9f;
    out = ComposeEye(tall, &q, 0, nullptr, 200);
    Check("compose: height by the fov's shape", out.height > 200);
    Image both = SideBySide(out, out, 8);
    Check("side by side", both.width == 408 && both.height == out.height);
}

void TestFormats() {
    Image out;
    const uint8_t bgra[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    Check("bgra converts", ToRgba8(87, bgra, 8, 2, 1, &out));
    Check("bgra swizzle", out.rgba[0] == 30 && out.rgba[1] == 20 && out.rgba[2] == 10 && out.rgba[3] == 40);
    Check("bgra swizzle 2", out.rgba[4] == 70 && out.rgba[7] == 80);
    const uint8_t rgba[4] = {1, 2, 3, 4};
    Check("rgba srgb kept", ToRgba8(29, rgba, 4, 1, 1, &out) && out.rgba[0] == 1 && out.rgba[3] == 4);
    const uint16_t half[4] = {0x3C00, 0x0000, 0x3800, 0x3800};  // 1, 0, 0.5, 0.5
    Check("half converts", ToRgba8(10, reinterpret_cast<const uint8_t*>(half), 8, 1, 1, &out));
    Check("half 1 -> 255, 0 -> 0", out.rgba[0] == 255 && out.rgba[1] == 0);
    Check("half 0.5 linear -> sRGB 188", out.rgba[2] == 188);
    Check("half alpha 0.5 -> 128", out.rgba[3] == 128);
    const uint32_t r10 = 1023u | (0u << 10) | (512u << 20) | (3u << 30);
    Check("r10g10b10a2 converts", ToRgba8(24, reinterpret_cast<const uint8_t*>(&r10), 4, 1, 1, &out));
    Check("r10g10b10a2 values", out.rgba[0] == 255 && out.rgba[1] == 0 && out.rgba[2] == 127 && out.rgba[3] == 255);
    Check("unknown format", !ToRgba8(2, rgba, 4, 1, 1, &out) && !FormatKnown(2));
    Near("half 2.0", HalfToFloat(0x4000), 2.0f);
    Near("half -1.5", HalfToFloat(0xBE00), -1.5f);
    // R11G11B10: 1.0 is exponent 15, mantissa 0
    const uint32_t one = (15u << 6) | ((15u << 6) << 11) | ((15u << 5) << 22);
    Check("r11g11b10 1.0", ToRgba8(26, reinterpret_cast<const uint8_t*>(&one), 4, 1, 1, &out) &&
                               out.rgba[0] == 255 && out.rgba[1] == 255 && out.rgba[2] == 255 && out.rgba[3] == 255);
    Quad q;
    Coverage c;
    c.visible = 0.72f;
    c.cutLeft = true;
    c.cutTop = true;
    const std::string line = Describe(0, q, c);
    Check("describe names the cut edges", line.find("cut left+top") != std::string::npos &&
                                              line.find("72% in view") != std::string::npos);
}

// --write <file.png>: a sample _fov.png (a HUD band low in view, a panel cut off on the right)
// for a look in any viewer.
void WriteSample(const char* path) {
    Eye eyes[2];
    for (int k = 0; k < 2; ++k) {
        eyes[k].fov = {k ? -0.75f : -0.95f, k ? 0.95f : 0.75f, 0.85f, -0.95f};
        eyes[k].pose.p[0] = k ? 0.032f : -0.032f;
    }
    Image hud;
    hud.width = 64;
    hud.height = 32;
    hud.rgba.assign(64 * 32 * 4, 0);
    for (uint32_t y = 0; y < 32; ++y)
        for (uint32_t x = 0; x < 64; ++x) {
            uint8_t* p = &hud.rgba[(y * 64 + x) * 4];
            if ((x / 8 + y / 8) % 2 == 0) {
                p[0] = 220;
                p[1] = 200;
                p[2] = 160;
                p[3] = 255;
            }
        }
    Quad quads[2];
    quads[0].pose.p[1] = -0.45f;
    quads[0].pose.p[2] = -1.2f;
    quads[0].width = 1.1f;
    quads[0].height = 0.55f;
    quads[0].hud = true;
    quads[0].rectW = 64;
    quads[0].rectH = 32;
    quads[1].pose.p[0] = 1.1f;
    quads[1].pose.p[2] = -1.4f;
    quads[1].width = 0.8f;
    quads[1].height = 0.5f;
    const Image both = SideBySide(ComposeEye(eyes[0], quads, 2, &hud, 900, 0), ComposeEye(eyes[1], quads, 2, &hud, 900, 1));
    const std::vector<uint8_t> file = png::Encode(both.rgba.data(), both.width, both.height, both.width * 4);
    if (FILE* f = std::fopen(path, "wb")) {
        std::fwrite(file.data(), 1, file.size(), f);
        std::fclose(f);
        std::printf("wrote %s (%ux%u, %zu bytes)\n", path, both.width, both.height, file.size());
        for (int k = 0; k < 2; ++k) std::printf("%s\n", Describe(k, quads[k], Cover(eyes[0], quads[k])).c_str());
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && !std::strcmp(argv[1], "--write")) {
        WriteSample(argv[2]);
        return 0;
    }
    TestPng();
    TestParse();
    TestProjection();
    TestCompose();
    TestFormats();
    std::printf("hud_snapshot_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
