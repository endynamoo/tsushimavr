// Offline checks for steady render (src/game/SteadyRender.h).

#include "game/SteadyRender.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace tsv::steady;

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

// A set as the game lays it out: numbers and types, the pins' types where they are known.
std::vector<uint8_t> MakeSet() {
    std::vector<uint8_t> set(kResultBytes, 0);
    for (int id = 0; id < kCount; ++id) {
        int32_t type = Float;
        for (const Pin& p : kPins) {
            if (p.id == id) type = p.type;
        }
        std::memcpy(&set[id * kEntry + kIdAt], &id, 4);
        std::memcpy(&set[id * kEntry + kTypeAt], &type, 4);
    }
    return set;
}

float GetF(const std::vector<uint8_t>& set, int id) {
    float v = 0.0f;
    std::memcpy(&v, &set[id * kEntry], 4);
    return v;
}

void SetF(std::vector<uint8_t>& set, int id, float v) { std::memcpy(&set[id * kEntry], &v, 4); }
}  // namespace

int main() {
    // When the gameplay values are forced.
    Check("off: never", !Force(false, true, true));
    Check("play: nothing to undo", !Force(true, false, false));
    Check("cutscene on the screen: the game's boost", !Force(true, true, false));
    Check("cutscene in Jin's eyes: gameplay quality", Force(true, true, true));

    {
        auto set = MakeSet();
        Check("a set looks like one", LooksLikeSet(set.data()));
        // The cutscene's boost.
        set[kDofHighQuality * kEntry] = 1;
        set[kTerrainCloseupMode * kEntry] = 1;
        SetF(set, kTerrainPomQuality, 3.0f);
        SetF(set, kFurShellCountMax, 32.0f);
        SetF(set, kLodAdjustActors, 4.0f);
        SetF(set, kLodAdjustLights, 1.0f);
        const Applied a = Apply(set.data());
        Check("five values written", a.changed == 5);
        Check("nothing skipped", a.skipped == 0);
        Check("DOF high quality off", set[kDofHighQuality * kEntry] == 0);
        Check("closeup mode off", set[kTerrainCloseupMode * kEntry] == 0);
        Check("POM back to 0", GetF(set, kTerrainPomQuality) == 0.0f);
        Check("fur shells at most 16", GetF(set, kFurShellCountMax) == 16.0f);
        Check("actor LOD back to 1", GetF(set, kLodAdjustActors) == 1.0f);
        Check("light LOD untouched at 1", GetF(set, kLodAdjustLights) == 1.0f);
        Check("the mask names the lights' pin as unchanged", (a.mask & (1u << 5)) == 0);
        const Applied b = Apply(set.data());
        Check("a second pass writes nothing", b.changed == 0);
    }
    // The eye pins: the cutscene's depth of field off in Jin's eyes (CUTSCENE-FLICKER.md).
    Check("eye pins: in Jin's eyes", ForceEye(false, true, true));
    Check("eye pins: not on the screen", !ForceEye(false, true, false));
    Check("eye pins: not in play", !ForceEye(false, false, false));
    Check("eye pins: cutscene_dof.txt keeps the game's", !ForceEye(true, true, true));
    {
        auto set = MakeSet();
        SetF(set, kDofRadius, 2.5f);
        SetF(set, kDofFocusDepth, 1100.0f);
        SetF(set, kNearClip, 50.0f);
        const Applied a = ApplyPins(set.data(), kEyePins, kEyePinCount);
        Check("eye pins: DOF radius 0", GetF(set, kDofRadius) == 0.0f);
        Check("eye pins: one written", a.changed == 1 && a.skipped == 0);
        Check("eye pins: the focus left alone", GetF(set, kDofFocusDepth) == 1100.0f);
        Check("eye pins: near clip left to ViewNear.h", GetF(set, kNearClip) == 50.0f);
        Check("eye pins: the steady pins untouched by them", ApplyPins(set.data(), kEyePins,
                                                                       kEyePinCount).changed == 0);
    }
    {
        auto set = MakeSet();
        SetF(set, kFurShellCountMax, 8.0f);  // fewer is cheaper: kept
        SetF(set, kLodAdjustActors, 1.0f);
        SetF(set, kLodAdjustLights, 1.0f);
        Apply(set.data());
        Check("fewer fur shells are kept", GetF(set, kFurShellCountMax) == 8.0f);
        SetF(set, kTerrainPomQuality, NAN);
        Apply(set.data());
        Check("a NAN POM becomes 0", GetF(set, kTerrainPomQuality) == 0.0f);
    }
    {
        auto set = MakeSet();
        const int wrong = 999;
        std::memcpy(&set[kDofHighQuality * kEntry + kIdAt], &wrong, 4);
        set[kDofHighQuality * kEntry] = 1;
        int32_t type = Float;  // DOF high quality should be a bool
        std::memcpy(&set[kTerrainCloseupMode * kEntry + kTypeAt], &type, 4);
        set[kTerrainCloseupMode * kEntry] = 1;
        const Applied a = Apply(set.data());
        Check("a wrong number is skipped", set[kDofHighQuality * kEntry] == 1);
        Check("a wrong type is skipped", set[kTerrainCloseupMode * kEntry] == 1);
        Check("both counted", a.skipped == 2);
    }
    {
        std::vector<uint8_t> junk(kResultBytes, 0xCD);
        Check("junk is not a set", !LooksLikeSet(junk.data()));
    }
    {
        auto play = MakeSet();
        auto cut = play;
        SetF(cut, 0, -6.0f);         // exposure
        cut[kDofHighQuality * kEntry] = 1;
        cut[kDofHighQuality * kEntry + 3] = 7;  // past a bool's byte: not a difference
        int ids[4] = {};
        const int n = Differs(cut.data(), play.data(), ids, 4);
        Check("two differ", n == 2);
        Check("in order", ids[0] == 0 && ids[1] == kDofHighQuality);
    }

    // Big story battles.
    Check("no battle: the player's scale", CapScale(4.0f, false, 2.0f) == 4.0f);
    Check("a battle caps it", CapScale(4.0f, true, 2.0f) == 2.0f);
    Check("under the cap: kept", CapScale(1.5f, true, 2.0f) == 1.5f);
    Check("nearer shadows are never raised", CapScale(0.5f, true, 1.0f) == 0.5f);
    Check("a valid cap", ValidCap(1.5f, kBigShadowCap) == 1.5f);
    Check("too big: the default", ValidCap(9.0f, kBigGrassCap) == kBigGrassCap);
    Check("NAN: the default", ValidCap(NAN, kBigShadowCap) == kBigShadowCap);
    Check("under 1: the default", ValidCap(0.5f, kBigShadowCap) == kBigShadowCap);

    std::printf("steady_render_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
