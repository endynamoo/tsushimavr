// Offline checks for the headset's own drawing (src/xr/EyeRedraw.h): when the eyes are drawn again
// and when the images drawn before are sent, eye_redraw.txt, and the 10 s line's counts.
//
//   build\bin\eye_redraw_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "xr/Comfort.h"
#include "xr/EyeRedraw.h"

using namespace tsv::eyeredraw;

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

Picture Still(uint64_t left, uint64_t right) {
    Picture p;
    p.still = true;
    p.chain = 7;
    p.image[0] = left;
    p.image[1] = right;
    p.moving = 1;
    return p;
}

void Words() {
    Check("words: no file or an empty one keeps", KeepsFromText(""));
    Check("words: always", !KeepsFromText("always\n"));
    Check("words: off, any case", !KeepsFromText("OFF"));
    Check("words: a word that only contains it", KeepsFromText("offset sometimes"));
    Check("words: a comment does not count", KeepsFromText("# always\n"));
    Check("words: after a comment line", !KeepsFromText("# why\nalways"));
}

void Decisions() {
    Keeper k;
    Check("first: drawn", k.Ask(Still(1, 2), 1000) == Why::First);
    // A drawing that failed is asked again.
    Check("a failed drawing: drawn", k.Ask(Still(1, 2), 1008) == Why::First);
    k.Drawn(Still(1, 2), 1008);
    Check("the same picture: kept", k.Ask(Still(1, 2), 1016) == Why::Keep);
    Check("a new left image", k.Ask(Still(3, 2), 1024) == Why::Image);
    Check("a new right image", k.Ask(Still(1, 4), 1024) == Why::Image);
    Picture moved = Still(1, 2);
    moved.moving = 2;
    Check("the vignette moved", k.Ask(moved, 1024) == Why::Moving);
    Picture busy = Still(1, 2);
    busy.still = false;
    Check("something up that moves", k.Ask(busy, 1024) == Why::Busy);
    k.Drawn(busy, 1024);
    Check("the frame after it, to take it away", k.Ask(Still(1, 2), 1032) == Why::Busy);
    k.Drawn(Still(1, 2), 1032);
    Check("then kept again", k.Ask(Still(1, 2), 1040) == Why::Keep);
    Check("kept to just under the bound", k.Ask(Still(1, 2), 1032 + kKeepMostMs - 1) == Why::Keep);
    Check("never longer than the bound", k.Ask(Still(1, 2), 1032 + kKeepMostMs) == Why::Old);
    Picture chain = Still(1, 2);
    chain.chain = 8;
    Check("another swapchain", k.Ask(chain, 1040) == Why::First);
    k.Forget();
    Check("forgotten: drawn", k.Ask(Still(1, 2), 1048) == Why::First);
    k.Drawn(Still(1, 2), 1048);
    k.SetOn(false);
    Check("eye_redraw.txt always", k.Ask(Still(1, 2), 1056) == Why::Always);
}

void Refused() {
    Keeper k;
    k.Ask(Still(1, 2), 1000);
    k.Drawn(Still(1, 2), 1000);
    Check("a drawn frame refused is no reason to stop", !k.Ended(false));
    Check("and it is drawn again", k.Ask(Still(1, 2), 1008) == Why::First);
    k.Drawn(Still(1, 2), 1008);
    Check("accepted", !k.Ended(true));
    Check("kept", k.Ask(Still(1, 2), 1016) == Why::Keep && !k.Ended(true));
    Check("a kept frame refused", k.Ask(Still(1, 2), 1024) == Why::Keep && k.Ended(false));
    k.Drawn(Still(1, 2), 1032);
    Check("every frame drawn from then on", k.Ask(Still(1, 2), 1040) == Why::Always);
    k.SetOn(true);
    Check("the file does not bring it back", k.Ask(Still(1, 2), 1048) == Why::Always && !k.Ended(false));
}

// bout410: 120 headset frames a second, a new pair every 31 ms: 32 drawings, the rest kept.
void Bout410() {
    Keeper k;
    int drawn = 0;
    for (int i = 0; i < 1200; ++i) {
        const uint64_t ms = 1000 + static_cast<uint64_t>(i * 8.333);
        const uint64_t pair = 1 + (ms - 1000) / 31;
        const Picture p = Still(2 * pair, 2 * pair + 1);
        if (k.Ask(p, ms) != Why::Keep) {
            ++drawn;
            k.Drawn(p, ms);
        }
    }
    Check("120 Hz over 32 pairs/s: a drawing a pair", drawn >= 320 && drawn <= 324);
    uint64_t counts[kWhys];
    k.Take(counts);
    char text[400];
    Describe(counts, 10.0, text, sizeof(text));
    Check("the line: all frames counted", std::strstr(text, "120.0 headset frames/s") != nullptr);
    Check("the line: fits", std::strlen(text) < 390);
    k.Take(counts);
    uint64_t sum = 0;
    for (const uint64_t c : counts) sum += c;
    Check("the counts start over", sum == 0);
}

void Hash() {
    tsv::comfort::Shape a, b;
    const size_t floats = (sizeof(a) - offsetof(tsv::comfort::Shape, innerTan)) / sizeof(float);
    Check("hash: every float after `draw`", floats * sizeof(float) + offsetof(tsv::comfort::Shape, innerTan) == sizeof(a));
    Check("hash: alike", HashFloats(&a.innerTan, floats) == HashFloats(&b.innerTan, floats));
    b.lowOuterTan = 0.001f;  // the last member
    Check("hash: the last member counts", HashFloats(&a.innerTan, floats) != HashFloats(&b.innerTan, floats));
    const float share = 0.5f, other = 0.51f;
    Check("hash: the UI's share", HashFloats(&share, 1) != HashFloats(&other, 1));
}

}  // namespace

int main() {
    Words();
    Decisions();
    Refused();
    Bout410();
    Hash();
    std::printf("eye_redraw_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
