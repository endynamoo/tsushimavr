// Offline checks for infinite_resolve.txt (src/game/InfiniteResolve.h): what the Resolve
// setter's hook stores, when the control thread tops Resolve up, and that the checked bytes
// hold the places the mod reads.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/InfiniteResolve.h"
#include "game/Mushin.h"

using namespace tsv::infiniteresolve;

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

uint32_t U32(const uint8_t* p) {
    uint32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

const float kNaN = std::numeric_limits<float>::quiet_NaN();
const float kInf = std::numeric_limits<float>::infinity();

void TestParse() {
    Check("parse: no file is off", !Parse(false, "") && !Parse(false, "on"));
    Check("parse: a file is on, whatever it says", Parse(true, "") && Parse(true, "1\r\n") &&
                                                       Parse(true, "off"));
}

void TestMax() {
    Check("max: the base is 3", Near(Max(0.0f), 3.0f));
    Check("max: plus the stat", Near(Max(2.0f), 5.0f) && Near(Max(0.5f), 3.5f));
    Check("max: a negative stat is not known", Max(-1.0f) < 0.0f);
    Check("max: not a number is not known", Max(kNaN) < 0.0f && Max(kInf) < 0.0f);
    Check("max: too much is not known", Max(kMost) < 0.0f && Max(kMost - kBase) > 0.0f);
}

void TestKeep() {
    // Off, or not Jin: the game's value, always.
    Check("keep: off stores what the game set", Near(Keep(false, true, 4.0f, 1.0f, 5.0f), 1.0f));
    Check("keep: not Jin stores what the game set", Near(Keep(true, false, 4.0f, 1.0f, 5.0f), 1.0f));
    // On: never under the maximum.
    Check("keep: a heal's spend stays full", Near(Keep(true, true, 5.0f, 4.0f, 5.0f), 5.0f));
    Check("keep: the revive's three stay full", Near(Keep(true, true, 3.0f, 0.0f, 3.0f), 3.0f));
    Check("keep: the clear (to 0) stays full", Near(Keep(true, true, 2.0f, 0.0f, 4.0f), 4.0f));
    Check("keep: a gain fills it", Near(Keep(true, true, 1.0f, 1.5f, 4.0f), 4.0f));
    Check("keep: the load from the save fills it", Near(Keep(true, true, 0.0f, 2.0f, 6.0f), 6.0f));
    Check("keep: full stays as the game set", Near(Keep(true, true, 5.0f, 5.0f, 5.0f), 5.0f));
    Check("keep: over the maximum is left", Near(Keep(true, true, 6.0f, 6.0f, 5.0f), 6.0f));
    Check("keep: not a number becomes the maximum", Near(Keep(true, true, 3.0f, kNaN, 5.0f), 5.0f));
    // On, the maximum not known: a spend is refused, a gain kept.
    Check("keep: no maximum: a spend is refused", Near(Keep(true, true, 3.0f, 2.0f, -1.0f), 3.0f));
    Check("keep: no maximum: a gain is kept", Near(Keep(true, true, 3.0f, 4.0f, -1.0f), 4.0f));
    Check("keep: no maximum and an odd old value: the game's",
          Near(Keep(true, true, kNaN, 2.0f, -1.0f), 2.0f) &&
              Near(Keep(true, true, 1000.0f, 2.0f, -1.0f), 2.0f));
}

void TestTopUp() {
    Check("top-up: off never", !TopUp(false, 0.0f, 5.0f));
    Check("top-up: under the maximum", TopUp(true, 0.0f, 5.0f) && TopUp(true, 4.5f, 5.0f));
    Check("top-up: full is left", !TopUp(true, 5.0f, 5.0f) && !TopUp(true, 5.0f - kSlack / 2, 5.0f));
    Check("top-up: over is left", !TopUp(true, 6.0f, 5.0f));
    Check("top-up: no maximum, nothing", !TopUp(true, 0.0f, -1.0f));
    Check("top-up: not a Resolve there, nothing written",
          !TopUp(true, kNaN, 5.0f) && !TopUp(true, -1.0f, 5.0f) && !TopUp(true, 1e9f, 5.0f));
}

void TestBytes() {
    // The hook is on the store, inside the checked bytes, and long enough for a jump (5).
    const uint32_t at = kSetHook - kSetCheck;
    Check("bytes: the hook is inside the check", at + 8 == sizeof(kSetBytes));
    const uint8_t store[] = {0xF3, 0x0F, 0x11, 0x89};  // movss [rcx+disp32], xmm1
    Check("bytes: the hook is the store of xmm1 to [rcx + disp32]",
          std::memcmp(kSetBytes + at, store, sizeof(store)) == 0);
    Check("bytes: the store is to Resolve", U32(kSetBytes + at + 4) == kResolveAt);
    const uint8_t load[] = {0xF3, 0x0F, 0x10, 0xB1};  // movss xmm6, [rcx+disp32]: the old one
    Check("bytes: the old value is read into xmm6 first",
          std::memcmp(kSetBytes + 3, load, sizeof(load)) == 0 && U32(kSetBytes + 7) == kResolveAt);
    Check("bytes: the reason is kept from r8", kSetBytes[0] == 0x4D && kSetBytes[1] == 0x8B &&
                                                   kSetBytes[2] == 0xF0);
    // The maximum's getter: [rbx + kMoreAt] plus the constant, a whole function.
    const uint8_t more[] = {0xF3, 0x0F, 0x10, 0x83};  // movss xmm0, [rbx+disp32]
    Check("bytes: the maximum reads the stat",
          std::memcmp(kMaxBytes + 14, more, sizeof(more)) == 0 && U32(kMaxBytes + 18) == kMoreAt);
    // addss xmm0, [rip+disp32] ends at the getter's +0x1E: the constant is kBaseConst.
    int32_t disp = 0;
    std::memcpy(&disp, kMaxBytes + 26, 4);
    Check("bytes: the maximum adds the base constant",
          kMaxBytes[22] == 0xF3 && kMaxBytes[25] == 0x05 &&
              kMaxGetter + 30u + static_cast<uint32_t>(disp) == kBaseConst);
    Check("bytes: the getter ends with ret", kMaxBytes[sizeof(kMaxBytes) - 1] == 0xC3);
    Check("bytes: the stat is 167 of the hero's floats at +0x43A8",
          kMoreAt == 0x43A8u + 167u * 4u && kResolveAt == 0x43A8u - 4u);
}

void TestMushin() {
    Check("mushin: its default place is Resolve's",
          tsv::mushin::kResolveAtDefault == kResolveAt);
    const tsv::mushin::Settings s = tsv::mushin::Parse(true, "");
    Check("mushin: the default settings use it, as a float",
          s.resolveAt == kResolveAt && !s.resolveInt && !s.resolveAtGiven);
}

}  // namespace

int main() {
    TestParse();
    TestMax();
    TestKeep();
    TestTopUp();
    TestBytes();
    TestMushin();
    std::printf("infinite_resolve: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
