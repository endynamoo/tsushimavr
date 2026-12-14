// Offline checks for native stereo's last open items (src/game/StereoFinish.h,
// docs/NATIVE-STEREO.md B12-D):
// 1. Its words in native_stereo.txt (off by default; the rest of the file and the other
//    workstreams' words not taken).
// 2. The fog's ping-pong with each eye's own pair: over pair ticks, skipped ticks and a start,
//    each eye reads what it wrote last (and never what the other eye wrote).
// 3. The unfolded inverse: the fold's inverse VP with each row's xyz minus d * w is the inverse
//    of the unfolded VP, and with the origin + d it puts a clip point where the right eye sees it.
// 4. The places on the game's exe when it is there (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's
//    folder), and refused on a copy with one byte changed in each part.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/StereoFinish.h"

using namespace tsv::syncstereo;
using namespace tsv::syncstereo::finish;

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

// --- 1. The words ----------------------------------------------------------------------------------

void TestWords() {
    const Words none = ParseWords(false, "fog_history=1\nfog_rays=1\nown_proxy=1\nparticle_eye=1\n");
    Check("no file: every word off", WordBits(none) == 0);
    const Words d = ParseWords(true, "on fallback\n");
    Check("`on` alone: every word off", WordBits(d) == 0);
    const Words w = ParseWords(true, "on\r\nFOG_HISTORY = 1\nsky_query=1\n");
    Check("fog_history read (any case, spaces), other words not taken", w.fogHistory);
    const Words r = ParseWords(true, "fog_rays on # the rays\n");
    Check("fog_rays read", r.fogRays && !r.fogHistory);
    const Words x = ParseWords(true, "own_proxy=yes\n");
    Check("own_proxy read", x.ownProxy && WordBits(x) == 4);
    const Words q = ParseWords(true, "particle_eye=1\n");
    Check("particle_eye read", q.particleEye && WordBits(q) == 8);
    const Words c = ParseWords(true, "# fog_history=1\nfog_history=1\nfog_history=0\n"
                                     "fog_history=maybe\n");
    Check("comments, the last value wins, a bad value leaves it", !c.fogHistory);
    Check("SameWords", SameWords(w, w) && !SameWords(w, c));
    // ParseSwitch is not changed by them.
    const Settings s = ParseSwitch(true, "on\nfog_history=1\nown_proxy=1\n");
    Check("ParseSwitch still reads `on`", s.mode == Mode::On);
}

// --- 2. The fog's ping-pong ------------------------------------------------------------------------

// One texture: what was last written into it (eye, pass number); -1 never.
struct Tex {
    int eye = -1;
    int pass = -1;
};

struct EyePair {
    Tex t[2];      // in slot order while laid out
    int lastP = -1;
};

// One fog pass of `eye` at parity p: laid out as the hook does, then the pass reads slot p and
// writes slot 1 - p. Returns what it read.
Tex Pass(EyePair* e, int eye, int p, int pass) {
    if (FogSwapWanted(e->lastP, p)) {
        const Tex t = e->t[0];
        e->t[0] = e->t[1];
        e->t[1] = t;
    }
    e->lastP = p;
    const Tex read = e->t[p];
    e->t[1 - p] = Tex{eye, pass};
    return read;
}

void TestFogPingPong() {
    EyePair left, right;
    int parity = 0;  // the render frame's word: frame end flips it at every call
    int pass = 0;
    int lastLeft = -1, lastRight = -1;
    bool own = true, never = true;
    // 40 ticks: pairs, with every 7th tick's second render skipped (one frame end only).
    for (int tick = 0; tick < 40; ++tick) {
        const Tex l = Pass(&left, 0, parity, pass);
        if (tick > 0) {
            own = own && l.eye == 0 && l.pass == lastLeft;
            never = never && l.eye != 1;
        }
        lastLeft = pass++;
        parity ^= 1;
        if (tick % 7 == 3) continue;  // no second render this tick
        const Tex r = Pass(&right, 1, parity, pass);
        if (lastRight >= 0) {
            own = own && r.eye == 1 && r.pass == lastRight;
            never = never && r.eye != 0;
        }
        lastRight = pass++;
        parity ^= 1;
    }
    Check("fog: each eye reads its own last write, over pair and skipped ticks", own);
    Check("fog: no eye ever reads the other's", never);
    // The game's own ping-pong (one shared pair) reads the other eye's: what B6 named.
    EyePair shared;
    shared.lastP = -1;
    parity = 0;
    int other = 0;
    for (int tick = 0; tick < 10; ++tick) {
        for (int eye = 0; eye < 2; ++eye) {
            const Tex t = shared.t[parity];
            if (t.eye >= 0 && t.eye != eye) ++other;
            shared.t[1 - parity] = Tex{eye, tick};
            parity ^= 1;
        }
    }
    Check("fog: the shared pair reads the other eye's every pass (the bug)", other == 19);
    Check("FogSwapWanted: unknown -> as it is", !FogSwapWanted(-1, 0) && !FogSwapWanted(-1, 1));
    Check("FogSwapWanted: the same parity -> swap", FogSwapWanted(0, 0) && FogSwapWanted(1, 1));
    Check("FogSwapWanted: the other parity -> as it is", !FogSwapWanted(0, 1) && !FogSwapWanted(1, 0));
}

// --- 3. The unfolded inverse ------------------------------------------------------------------------

void GameProjection(float tanH, float tanV, float n, float f, float out[16]) {
    std::memset(out, 0, 16 * sizeof(float));
    out[0] = 1.0f / tanH;
    out[5] = 1.0f / tanV;
    out[10] = -n / (f - n);
    out[11] = 1.0f;
    out[14] = n * f / (f - n);
}

void Mul(const float a[16], const float b[16], float out[16]) {
    float r[16];
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] +
                           a[i * 4 + 3] * b[12 + j];
        }
    }
    std::memcpy(out, r, sizeof(r));
}

void RowTimes(const double row[4], const float m[16], double out[4]) {
    for (int j = 0; j < 4; ++j) {
        out[j] = row[0] * m[j] + row[1] * m[4 + j] + row[2] * m[8 + j] + row[3] * m[12 + j];
    }
}

// Gauss-Jordan inverse, in double.
bool Inverse(const float m[16], float out[16]) {
    double a[4][8];
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            a[i][j] = m[i * 4 + j];
            a[i][4 + j] = i == j ? 1.0 : 0.0;
        }
    }
    for (int c = 0; c < 4; ++c) {
        int pivot = c;
        for (int r = c + 1; r < 4; ++r) {
            if (std::fabs(a[r][c]) > std::fabs(a[pivot][c])) pivot = r;
        }
        if (std::fabs(a[pivot][c]) < 1e-12) return false;
        for (int j = 0; j < 8; ++j) std::swap(a[c][j], a[pivot][j]);
        const double inv = 1.0 / a[c][c];
        for (int j = 0; j < 8; ++j) a[c][j] *= inv;
        for (int r = 0; r < 4; ++r) {
            if (r == c) continue;
            const double k = a[r][c];
            for (int j = 0; j < 8; ++j) a[r][j] -= k * a[c][j];
        }
    }
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) out[i * 4 + j] = static_cast<float>(a[i][4 + j]);
    }
    return true;
}

void TestUnfold() {
    // A view rotation (rows: the camera's right, up, forward as slot 43 builds it), the game's
    // projection, VP = V P; the fold VP' = T(-d) VP (row 3 minus d . rows 0-2).
    const float h = 0.7f, pch = -0.2f;
    const float f3[3] = {std::cos(h) * std::cos(pch), std::sin(h) * std::cos(pch), std::sin(pch)};
    const float l3[3] = {-std::sin(h), std::cos(h), 0.0f};
    const float u3[3] = {f3[1] * l3[2] - f3[2] * l3[1], f3[2] * l3[0] - f3[0] * l3[2],
                         f3[0] * l3[1] - f3[1] * l3[0]};
    // Columns: right = -L, up = U, forward = F (B2).
    float v[16] = {};
    for (int i = 0; i < 3; ++i) {
        v[i * 4 + 0] = -l3[i];
        v[i * 4 + 1] = u3[i];
        v[i * 4 + 2] = f3[i];
    }
    v[15] = 1.0f;
    float p[16], vp[16];
    GameProjection(0.9f, 0.85f, 0.05f, 4000.0f, p);
    Mul(v, p, vp);
    const float d[3] = {0.064f * -l3[0], 0.064f * -l3[1], 0.064f * -l3[2]};  // 6.4 cm to the right
    float folded[16];
    std::memcpy(folded, vp, sizeof(folded));
    for (int j = 0; j < 4; ++j) {
        folded[12 + j] -= d[0] * vp[j] + d[1] * vp[4 + j] + d[2] * vp[8 + j];
    }
    float invFolded[16], invVp[16];
    Check("inverses", Inverse(folded, invFolded) && Inverse(vp, invVp));
    float unfolded[16];
    std::memcpy(unfolded, invFolded, sizeof(unfolded));
    for (int r = 0; r < 4; ++r) UnfoldInverseRow(unfolded + r * 4, d);
    double worst = 0.0;
    for (int i = 0; i < 16; ++i) worst = std::fmax(worst, std::fabs(unfolded[i] - invVp[i]));
    Check("the unfolded rows are inv(VP) (1e-4)", worst < 1e-4);
    // A clip point of the right eye: with the folded inverse it lands relative to the LEFT
    // origin; unfolded, relative to the right eye; the same world point either way.
    const float leftOrigin[4] = {1200.0f, -300.0f, 40.0f, 1.0f};
    float rightOrigin[4];
    std::memcpy(rightOrigin, leftOrigin, sizeof(rightOrigin));
    EyeOrigin(rightOrigin, d);
    Check("EyeOrigin: + d, w kept", std::fabs(rightOrigin[0] - leftOrigin[0] - d[0]) < 1e-3f &&
                                        rightOrigin[3] == 1.0f);
    const double clip[4] = {0.3, -0.2, 0.01, 1.0};
    double a[4], b[4];
    RowTimes(clip, invFolded, a);
    RowTimes(clip, unfolded, b);
    double err = 0.0;
    for (int i = 0; i < 3; ++i) {
        const double fromLeft = leftOrigin[i] + a[i] / a[3];
        const double fromRight = rightOrigin[i] + b[i] / b[3];
        err = std::fmax(err, std::fabs(fromLeft - fromRight));
    }
    Check("the same world point from both (1e-3)", err < 1e-3);
    // The rays' xyz without a divide (the pass keeps xyz only): folded they carry d once per
    // unit of w, unfolded they do not.
    const double dir[4] = {0.3, -0.2, 0.0, 1.0};
    RowTimes(dir, invFolded, a);
    RowTimes(dir, unfolded, b);
    double lean = 0.0;
    for (int i = 0; i < 3; ++i) lean = std::fmax(lean, std::fabs((a[i] - b[i]) - d[i] * a[3]));
    Check("the folded ray leans by d * w; the unfolded does not", lean < 1e-4);
}

// --- 4. The places ------------------------------------------------------------------------------

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    FileText text;
    Check("the exe has a .text section", TextOfFile(exe.data(), exe.size(), &text));
    if (!text.data) return;
    if (exe.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: the exe is not the pinned build (%zu bytes)\n", exe.size());
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) { return FetchText(text, rva, size); };
    const Places p = CheckPlaces(fetch);
    Check("the exe: the fog's places as written", p.fog);
    Check("the exe: the proxy buffers' places as written", p.proxy);
    Check("the exe: the particles' camera places as written", p.particles);
    Check("the exe: the fog composite's places as written", p.composite);

    // A copy with one byte changed: that part refused, the others still found.
    std::vector<uint8_t> copy(text.data, text.data + text.size);
    FileText moved = text;
    moved.data = copy.data();
    const auto fetchCopy = [&](uint32_t rva, size_t size) { return FetchText(moved, rva, size); };
    const auto flip = [&](uint32_t rva) { copy[rva - text.rva] ^= 0xFF; };
    flip(kFogRows);  // the mulps after the inverse VP's rows
    Places q = CheckPlaces(fetchCopy);
    Check("a changed fog pass: fog refused", !q.fog);
    flip(kFogRows);
    flip(kFogCalls[1] + 1);  // a caller's call moved
    q = CheckPlaces(fetchCopy);
    Check("a moved fog call: fog refused", !q.fog);
    flip(kFogCalls[1] + 1);
    flip(0x607762 + 4);  // the making's release call moved
    q = CheckPlaces(fetchCopy);
    Check("a moved release in the fog's making: fog refused", !q.fog);
    flip(0x607762 + 4);
    flip(0x7880C1 + 1);  // the RPS array's stride
    q = CheckPlaces(fetchCopy);
    Check("a changed proxy init: proxy refused, fog found", q.fog && !q.proxy);
    flip(0x7880C1 + 1);
    flip(0x787400 + 1);  // the worker's map call moved
    q = CheckPlaces(fetchCopy);
    Check("a moved worker map: proxy refused", !q.proxy);
    flip(0x787400 + 1);
    flip(0x74F366 + 4);  // +0x880 -> another field
    q = CheckPlaces(fetchCopy);
    Check("a changed particle camera read: particles refused, fog found", q.fog && !q.particles);
    flip(0x74F366 + 4);
    flip(kCompositeAccum + 20);  // the composite reads another slot
    q = CheckPlaces(fetchCopy);
    Check("a changed composite read: composite refused, fog found", q.fog && !q.composite);
    flip(kCompositeAccum + 20);
    flip(kCompositeRead + 13);  // its index call moved
    q = CheckPlaces(fetchCopy);
    Check("a moved composite call: composite refused", !q.composite);
    flip(kCompositeRead + 13);
    flip(kFogRows);
    q = CheckPlaces(fetchCopy);
    Check("no fog: no composite", !q.fog && !q.composite);
    flip(kFogRows);
    q = CheckPlaces(fetchCopy);
    Check("the copy put back: composite found", q.composite);
    Check("the copy put back: found", q.fog);
    Check("the copy put back: proxy found", q.proxy);
    Check("the copy put back: particles found", q.particles);
}

void TestComposite() {
    // fix/ns-canopy-light: only the composite of the right render whose fog pass had our textures.
    Check("composite: no right pass: not ours", CompositeVerdict(false, 0, 0, 5, 0x20) ==
                                                    CompositeRead::NotOurs);
    Check("composite: another tick: not ours",
          CompositeVerdict(true, 4, 0, 5, 0x20) == CompositeRead::NotOurs);
    Check("composite: the pass's tick, the slot it wrote: replace",
          CompositeVerdict(true, 5, 0, 5, 0x20) == CompositeRead::Replace &&
              CompositeVerdict(true, 5, 1, 5, 0x00) == CompositeRead::Replace);
    Check("composite: the other parity (the left render): not ours",
          CompositeVerdict(true, 5, 0, 5, 0x00) == CompositeRead::NotOurs);
    Check("composite: an odd slot", CompositeVerdict(true, 5, 0, 5, 0x40) == CompositeRead::BadSlot);
    // The model: with fog_history=1 the right render's composite read the game's slot 1 - q
    // after the swap was undone, which holds the left eye's write of the tick before.
    EyePair left, right;
    int parity = 0;
    bool gameSlotIsLeftOld = true, oursIsFresh = true;
    for (int tick = 0; tick < 12; ++tick) {
        Pass(&left, 0, parity, tick * 2);
        parity ^= 1;
        Pass(&right, 1, parity, tick * 2 + 1);
        const int slot = 1 - parity;
        if (tick > 1) {
            gameSlotIsLeftOld = gameSlotIsLeftOld && left.t[slot].eye == 0 &&
                                left.t[slot].pass == (tick - 1) * 2;
            oursIsFresh = oursIsFresh && right.t[slot].eye == 1 && right.t[slot].pass == tick * 2 + 1;
        }
        parity ^= 1;
    }
    Check("composite: the game's slot is the left eye's of the tick before (the bug)",
          gameSlotIsLeftOld);
    Check("composite: the right pair's slot is the right eye's of this render (the fix)", oursIsFresh);
    Check("composite: fog_composite read, off by default",
          ParseWords(true, "on\nfog_composite=1").fogComposite &&
              !ParseWords(true, "on").fogComposite && WordBits(ParseWords(true, "fog_composite=1")) == 16);
}

void TestTables() {
    bool ok = true;
    for (const ProxyBuffer& b : kProxyBuffers) {
        ok = ok && b.stride > 0 && b.count > 0 && b.offset >= 0x30E0 && b.offset <= 0x3338 &&
             (b.offset & 7) == 0 && b.name && *b.name;
    }
    Check("the proxy buffers' table", ok && kProxyBufferCount == 4);
    Check("the fog's history slots follow Final and Light", kFogHistory == kFogTextures + 2 * 0x20);
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestFogPingPong();
    TestUnfold();
    TestTables();
    TestComposite();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env
                  : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\"
                    "Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
