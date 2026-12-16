// The native stereo profile (src/game/StereoProfile.h, docs/NATIVE-STEREO.md B13-profile): its
// words, when it is in force, the layers and the sun distance it replaces, the sun's near
// cascade splits, and the split code's bytes in the game's exe when it is there (read only).

#define _CRT_SECURE_NO_WARNINGS

#include "game/StereoProfile.h"
#include "game/StereoGeometry.h"  // B13 shadow fade: its bytes, checked here too

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace tsv::stereoprofile;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

void Words() {
    Settings s = Parse(false, "grass 4");
    // One set of radii (2026-12-16): grass 2.7, flowers 1.35, far 1 (67.5 m, 67.5 m, 420 m under
    // native stereo), bushes 1.5, shadows 1 (2 flickered the tree-top shadows), near 1 (the flat
    // game's cascades), lod 6.
    Check(!s.file && s.on && s.grass == 2.7f && s.flowers == 1.35f && s.farLayer == 1.0f &&
              s.bushes == 1.5f && s.shadows == 1.0f && s.nearShadows == 1.0f && s.lod == 6.0f,
          "no file: the defaults, in force (near 1: the flat game's)");
    s = Parse(true, "");
    Check(s.file && s.on && s.grass == 2.7f, "an empty file: the defaults");
    s = Parse(true, "grass 3\nflowers=4\nFAR 2\nbushes 1\nshadows 1.5\nnear 2.5\nlod 2\n");
    Check(s.grass == 3.0f && s.flowers == 4.0f && s.farLayer == 2.0f && s.bushes == 1.0f &&
              s.shadows == 1.5f && s.nearShadows == 2.5f && s.lod == 2.0f,
          "every word, '=' and upper case");
    s = Parse(true, "off\n");
    Check(!s.on, "off");
    s = Parse(true, "off\non\n");
    Check(s.on, "the last of on/off wins");
    s = Parse(true, "near game\n");
    Check(s.nearShadows == kNearGame, "near game");
    s = Parse(true, "near off\n");
    Check(s.nearShadows == kNearGame, "near off is near game");
    s = Parse(true, "grass 9\nflowers 0\nnear 10\nlod 0.1\nshadows x\n");
    Check(s.grass == 2.7f && s.flowers == 1.35f && s.nearShadows == 1.0f && s.lod == 6.0f &&
              s.shadows == 1.0f,
          "out of range or not a number: the defaults");
    s = Parse(true, "# grass 4\ngrass 1.5 # a note\nnear 1\nnear 2\n");
    Check(s.grass == 1.5f && s.nearShadows == 2.0f, "comments, the last wins");
    s = Parse(true, "lod 8\n");
    Check(s.lod == 8.0f, "lod 8 (up to 8 since 2026-12-15, far flicker)");
    s = Parse(true, "lod 9\n");
    Check(s.lod == 6.0f, "lod 9 is out of range: the default");
    s = Parse(true, "grass\n");
    Check(s.grass == 2.7f, "a word without a value");
    Check(Same(Parse(true, "near 2"), Parse(true, "near=2\n")), "Same");
    Check(!Same(Parse(true, "near 2"), Parse(true, "near 3")), "not Same");
    Check(!Same(Parse(false, ""), Parse(true, "")), "the file's presence counts");
}

void InForce() {
    Settings s;
    Check(Active(s, true), "pairs run: in force");
    Check(!Active(s, false), "alternate eyes: not in force");
    s.on = false;
    Check(!Active(s, true), "off: not in force");
}

void Layers_() {
    tsv::foliage::Targets t;
    t.scale[tsv::foliage::kGrass] = 4.0f;
    t.scale[tsv::foliage::kFlowers] = 6.0f;
    t.scale[tsv::foliage::kFar] = 1.5f;
    t.scale[tsv::foliage::kBushes] = 1.5f;
    t.scale[tsv::foliage::kShadows] = 1.0f;
    t.align = true;
    Settings s;
    tsv::foliage::Targets a = Layers(t, s, false);
    Check(a.scale[tsv::foliage::kGrass] == 4.0f && a.scale[tsv::foliage::kFlowers] == 6.0f,
          "not in force: foliage.txt's");
    s.grass = 2.0f;  // other than foliage.txt's, so the profile's are seen
    s.flowers = 2.0f;
    a = Layers(t, s, true);
    Check(a.scale[tsv::foliage::kGrass] == 2.0f && a.scale[tsv::foliage::kFlowers] == 2.0f &&
              a.scale[tsv::foliage::kFar] == 1.0f && a.scale[tsv::foliage::kBushes] == 1.5f &&
              a.align,
          "in force: the profile's layers, align kept");
    Check(SunShadows(2.0f, s, false) == 2.0f, "sun shadows: the file's when not in force");
    Check(SunShadows(2.0f, s, true) == 1.0f, "sun shadows: the profile's in force");
}

void Splits() {
    // The headset: fov 1.92, factor 0.9 / 1.92; the game's splits 910 and 3000 cm times it.
    const float factor = 0.9f / 1.92f;
    float sp[3] = {910.0f * factor, 3000.0f * factor, 0.0f};
    NearSplits(sp, factor, 1.0f, 50000.0f);
    Check(Near(sp[0], 910.0f, 0.1f) && Near(sp[1], 3000.0f, 0.1f) && sp[2] == 0.0f,
          "near 1: the flat game's splits, an unused split stays 0");
    float sp3[3] = {910.0f * factor, 3000.0f * factor, 0.0f};
    NearSplits(sp3, factor, 3.0f, 50000.0f);
    Check(Near(sp3[0], 2730.0f, 0.5f) && Near(sp3[1], 9000.0f, 1.0f), "near 3: three times the flat");
    float game[3] = {910.0f * factor, 3000.0f * factor, 0.0f};
    const float before[3] = {game[0], game[1], game[2]};
    NearSplits(game, factor, kNearGame, 50000.0f);
    Check(game[0] == before[0] && game[1] == before[1] && game[2] == before[2], "near game: as is");
    float capped[3] = {910.0f * factor, 3000.0f * factor, 0.0f};
    NearSplits(capped, factor, 6.0f, 25000.0f);
    Check(Near(capped[0], 5460.0f, 1.0f) && Near(capped[1], 15000.0f, 1.0f),
          "near 6 with the far end 250 m: the second split capped at 60% of it");
    float order[3] = {910.0f * factor, 3000.0f * factor, 0.0f};
    NearSplits(order, factor, 6.0f, 8000.0f);
    Check(order[0] <= order[1] && Near(order[1], 4800.0f, 1.0f), "capped splits stay in order");
    float flat[3] = {910.0f, 3000.0f, 0.0f};
    NearSplits(flat, 1.0f, 2.0f, 50000.0f);
    Check(Near(flat[0], 1820.0f) && Near(flat[1], 6000.0f), "flat (factor 1): times near");
    Check(NearSplit(-5.0f, factor, 3.0f, 50000.0f) == -5.0f, "not a distance: left alone");
    Check(NearSplit(910.0f, 0.0f, 3.0f, 50000.0f) == 910.0f, "a bad factor: left alone");
    Check(NearSplit(910.0f, factor, 9.0f, 50000.0f) == 910.0f, "near out of range: left alone");
}

void Bytes() {
    namespace geo = tsv::syncstereo::geometry;
    Check(geo::kShadowFadeCut - geo::kShadowFadeBytesAt == 9 &&
              geo::kShadowFadeBytes[9] == 0x80 && geo::kShadowFadeBytes[11] == 0xDC,
          "shadow fade: the hook is the cut byte's test");
    Check(geo::kShadowFadeKeep - geo::kShadowFadeBytesAt == 18 &&
              geo::kShadowFadeBytes[18] == 0x80 && geo::kShadowFadeBytes[19] == 0x3D,
          "shadow fade: the uncut path is the debug byte's test");
    Check(geo::kShadowFadeCut + 7 + 2 + 0x0D == geo::kShadowFadeZeroAt,
          "shadow fade: the cut's jump lands on the zeroing");
    Check(sizeof(kSplitBytes) == 36, "the pattern's length");
    Check(kSplitStore == 0x6541E2, "the hook is at the first store");
    Check(kSplitBytes[kSplitStore - kSplitScale] == 0xF3 &&
              kSplitBytes[kSplitStore - kSplitScale + 4] == 0x20,
          "the hooked instruction is movss [rbp+0x20], xmm7 (5 bytes)");
}

// The game's exe, read only: the split code at its place (the pinned build).
void Exe(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (file.size() < 0x400) return;
    uint32_t pe = 0;
    std::memcpy(&pe, file.data() + 0x3C, 4);
    uint16_t sections = 0, optSize = 0;
    std::memcpy(&sections, file.data() + pe + 6, 2);
    std::memcpy(&optSize, file.data() + pe + 20, 2);
    const size_t table = pe + 24 + optSize;
    for (uint16_t i = 0; i < sections; ++i) {
        const uint8_t* h = file.data() + table + 40 * i;
        uint32_t vsize = 0, rva = 0, rawSize = 0, raw = 0;
        std::memcpy(&vsize, h + 8, 4);
        std::memcpy(&rva, h + 12, 4);
        std::memcpy(&rawSize, h + 16, 4);
        std::memcpy(&raw, h + 20, 4);
        namespace geo = tsv::syncstereo::geometry;
        if (geo::kShadowFadeBytesAt >= rva && geo::kShadowFadeZeroAt + 16 <= rva + rawSize) {
            const bool fade =
                std::memcmp(file.data() + raw + (geo::kShadowFadeBytesAt - rva), geo::kShadowFadeBytes,
                            sizeof(geo::kShadowFadeBytes)) == 0 &&
                std::memcmp(file.data() + raw + (geo::kShadowFadeZeroAt - rva), geo::kShadowFadeZero,
                            sizeof(geo::kShadowFadeZero)) == 0;
            std::printf("game exe: the shadow filter's fade cut at +0x%X %s\n", geo::kShadowFadeCut,
                        fade ? "as known" : "NOT as known (another build?)");
            if (file.size() == 29413840) Check(fade, "pinned exe: the shadow fade's bytes");
        }
        if (kSplitScale >= rva && kSplitScale + sizeof(kSplitBytes) <= rva + rawSize) {
            const size_t at = raw + (kSplitScale - rva);
            const bool same = std::memcmp(file.data() + at, kSplitBytes, sizeof(kSplitBytes)) == 0;
            std::printf("game exe: the split code at +0x%llX %s\n",
                        static_cast<unsigned long long>(kSplitScale),
                        same ? "as known" : "NOT as known (another build?)");
            if (file.size() == 29413840) Check(same, "pinned exe: the split code's bytes");
            return;
        }
    }
}

}  // namespace

int main() {
    Words();
    InForce();
    Layers_();
    Splits();
    Bytes();
    std::string exe;
    if (const char* env = std::getenv("TSUSHIMAVR_GAME_EXE")) exe = env;
    if (exe.empty()) {
        exe = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S "
              "CUT\\GhostOfTsushima.exe";
    }
    Exe(exe);
    std::printf("stereo_profile_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
