// Offline checks for native stereo's right-eye shadow probe (src/game/StereoShadowProbe.h,
// docs/NATIVE-STEREO.md "B13-right-radius", fix/ns-right-radius):
// 1. shadow_probe= (off by default, any case, a comment after, the last wins, nothing without the
//    file).
// 2. The comparison of two renders: equal shots, another caster count, a cascade drawn in one
//    render only, matrices that differ, another tick, the proxy kinds and the table's room.
// 3. The places on the game's exe when it is there (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's
//    folder), refused with a byte changed.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/StereoShadowProbe.h"

using namespace tsv::syncstereo;
using namespace tsv::syncstereo::shadowprobe;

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

// --- 1. The word -------------------------------------------------------------------------------------

void TestWords() {
    Check("no file: off", !ParseWords(false, "shadow_probe=1\n").on);
    Check("not in the file: off", !ParseWords(true, "on\nhistory_cut=right\n").on);
    Check("=1", ParseWords(true, "on\nshadow_probe=1\n").on);
    Check("any case, a space, a comment after",
          ParseWords(true, "SHADOW_PROBE on  # the probe\r\n").on);
    Check("the last wins", !ParseWords(true, "shadow_probe=1\nshadow_probe=0\n").on &&
                               ParseWords(true, "shadow_probe=off\nshadow_probe=yes\n").on);
    Check("a bad value leaves it", ParseWords(true, "shadow_probe=1\nshadow_probe=maybe\n").on);
    Check("a commented line is not read", !ParseWords(true, "# shadow_probe=1\n").on);
    Check("another word is not it", !ParseWords(true, "shadow_probes=1\nprobe=1\n").on);
}

// --- 2. The comparison --------------------------------------------------------------------------------

Eye MakeEye(uint32_t counter) {
    Eye e;
    e.Clear(counter);
    for (int v = 0; v < 2; ++v) {
        for (int c = 0; c < 4; ++c) {
            e.drawn[v][c] = 1;
            e.casters[v][c] = 100 * (v + 1) + c;
        }
    }
    e.flags[0] = 0x80000001u;
    e.proxy[0] = 500;
    e.flags[1] = 0x80000800u;
    e.proxy[1] = 900;
    return e;
}

void TestCompare() {
    {
        Stats s;
        const Eye l = MakeEye(7), r = MakeEye(7);
        s.Add(l, r);
        Check("equal: one tick, nothing differs", s.ticks == 1 && !s.AnyDiffers());
        Check("equal: caster sums", s.cascade[1][3].both == 1 && s.cascade[1][3].left == 203 &&
                                        s.cascade[1][3].right == 203);
        Check("equal: the line says so", s.Text().find("1.3 203/203 0") != std::string::npos &&
                                             s.Text().find("0x800 900/900 0") != std::string::npos);
    }
    {
        Stats s;
        Eye l = MakeEye(7), r = MakeEye(7);
        r.casters[0][2] = 40;  // the right render's cascade 0.2 lost casters
        s.Add(l, r);
        Check("fewer casters on the right: differs", s.AnyDiffers() && s.cascade[0][2].differ == 1 &&
                                                         s.cascade[0][2].worstLeft == 102 &&
                                                         s.cascade[0][2].worstRight == 40);
        Check("the line names it", s.Text().find("0.2 102/40 1 (102/40)") != std::string::npos);
    }
    {
        Stats s;
        Eye l = MakeEye(7), r = MakeEye(7);
        r.drawn[1][1] = 0;
        r.casters[1][1] = -1;  // not drawn in the right render at all
        s.Add(l, r);
        Check("drawn in the left only", s.cascade[1][1].leftOnly == 1 && s.cascade[1][1].both == 0 &&
                                            s.AnyDiffers());
        Check("the line names it", s.Text().find("drawn 1/0") != std::string::npos);
    }
    {
        Stats s;
        Eye l = MakeEye(7), r = MakeEye(7);
        r.lightLeft = 40;
        r.lightRight = 40;
        r.lightDiffer = 3;
        r.lightFirst = 12;
        s.Add(l, r);
        Check("matrices that differ", s.lightTicks == 1 && s.lightDiff == 1 && s.lightMost == 3 &&
                                          s.lightFirst == 12 && s.AnyDiffers());
        r.lightDiffer = 0;
        r.lightFirst = -1;
        Stats t;
        t.Add(l, r);
        Check("matrices equal", t.lightTicks == 1 && !t.lightDiff && !t.AnyDiffers());
    }
    {
        Stats s;
        Eye l = MakeEye(7), r = MakeEye(7);
        r.proxy[1] = 700;
        s.Add(l, r);
        Check("fewer proxy items for a view kind", s.flag[1].differ == 1 && s.AnyDiffers() &&
                                                       s.Text().find("0x800 900/700 1") != std::string::npos);
    }
    {
        Stats s;
        Eye l = MakeEye(7), r = MakeEye(8);
        s.Add(l, r);
        Eye bad = MakeEye(7);
        bad.valid = false;
        s.Add(l, bad);
        Check("another tick or no second render: not compared", s.ticks == 0 && s.unpaired == 2);
        Check("nothing compared: the line", s.Text().find("0 ticks compared (2 without both") == 0 &&
                                                s.Text().find("none drawn") != std::string::npos);
    }
    {
        // The matrices.
        std::vector<uint8_t> a(4 * kMatrixBytes, 0), b(4 * kMatrixBytes, 0);
        int differ = -1, first = -2;
        CompareMatrices(a.data(), 4, b.data(), 4, &differ, &first);
        Check("matrices: equal", differ == 0 && first == -1);
        b[2 * kMatrixBytes + 5] = 1;
        b[3 * kMatrixBytes] = 1;
        CompareMatrices(a.data(), 4, b.data(), 4, &differ, &first);
        Check("matrices: two differ, the first #2", differ == 2 && first == 2);
        CompareMatrices(a.data(), 4, b.data(), 2, &differ, &first);
        Check("matrices: only the common count", differ == 0 && first == -1);
    }
    {
        uint32_t keys[kFlagSlots] = {};
        Check("slots: a new kind, the same kind", SlotOf(keys, 1) == 0 && SlotOf(keys, 0x800) == 1 &&
                                                      SlotOf(keys, 1) == 0);
        Check("slots: flags 0 is a kind too", SlotOf(keys, 0) == 2 && keys[2] == 0x80000000u);
        for (uint32_t f = 10; f < 20; ++f) SlotOf(keys, f);
        Check("slots: past the room, the last", SlotOf(keys, 99) == kFlagSlots - 1);
    }
}

// --- 3. The places ------------------------------------------------------------------------------------

void TestPlacesTable() {
    Check("the draw hook is 8 bytes into its check", kDrawSite == kDrawCheck + 8);
    Check("the proxy hook is 9 bytes into its check", kProxySite == kProxyCheck + 9);
    Check("every pattern parses", PatternSize(kProbePieces[0].pattern) == 22 &&
                                      PatternSize(kProbePieces[1].pattern) == 43 &&
                                      PatternSize(kProbePieces[2].pattern) == 24);
}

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
    Check("the exe: the draw's caster range", p.draw);
    Check("the exe: the matrices' upload", p.upload);
    Check("the exe: the proxy walk's accept", p.proxy);
    std::vector<uint8_t> copy(text.data, text.data + text.size);
    FileText moved = text;
    moved.data = copy.data();
    const auto fetchCopy = [&](uint32_t rva, size_t size) {
        return FetchText(moved, rva, size);
    };
    const uint32_t at[] = {kDrawSite + 2, kUploadSite + 18, kProxySite + 3};
    bool refused = true;
    for (int i = 0; i < 3; ++i) {
        copy[at[i] - text.rva] ^= 0xFF;
        const Places q = CheckPlaces(fetchCopy);
        if ((i == 0 && q.draw) || (i == 1 && q.upload) || (i == 2 && q.proxy)) refused = false;
        copy[at[i] - text.rva] ^= 0xFF;
    }
    const Places back = CheckPlaces(fetchCopy);
    Check("a byte changed at each place: refused; put back: found",
          refused && back.draw && back.upload && back.proxy);
    // A call elsewhere: the draw's set-up call moved by one.
    copy[kDrawCheck + 4 - text.rva] += 1;
    Check("the draw's set-up call elsewhere: refused", !CheckPlaces(fetchCopy).draw);
    copy[kDrawCheck + 4 - text.rva] -= 1;
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestCompare();
    TestPlacesTable();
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
