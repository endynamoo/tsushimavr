// Offline checks for Jin's jump on his own clock in Mushin's focus (src/game/JumpClock.h): the
// sites (each a load of the game's dt, hooked where the register holds it), his dt (x his real
// time, held sane, only the game's dt as loaded), and the jump's clocks moved back by the time he
// gained (whole ticks, the rest carried, a new jump from nothing). And the physics it is for: a
// jump integrated with his dt in the slowed world rises as high, in the same real time, as the
// same jump at normal time.
//
//   build\bin\jump_clock_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/JumpClock.h"

using namespace tsv::jumpclock;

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

bool Near(float a, float b, float tolerance = 1e-5f) { return std::fabs(a - b) < tolerance; }

// movss xmm, [rip + disp32]: the register, the target, the length; -1 if not such a load.
int LoadOf(const uint8_t* b, uintptr_t at, uintptr_t* target, int* length) {
    const int rex = b[1] == 0x44 ? 1 : 0;
    if (b[0] != 0xF3 || b[1 + rex] != 0x0F || b[2 + rex] != 0x10) return -1;
    const uint8_t modrm = b[3 + rex];
    if ((modrm & 0xC7) != 0x05) return -1;
    int32_t disp = 0;
    std::memcpy(&disp, b + 4 + rex, 4);
    *length = 8 + rex;
    *target = at + static_cast<uintptr_t>(*length) + static_cast<intptr_t>(disp);
    return ((modrm >> 3) & 7) + (rex ? 8 : 0);
}

void TestSites() {
    Check("sites: five", kSiteCount == 5);
    int entries = 0;
    for (const Site& s : kSites) {
        Check("site: says what it is", s.what && std::strlen(s.what) > 10);
        uintptr_t target = 0;
        int length = 0;
        const int reg = LoadOf(s.bytes, s.check, &target, &length);
        Check("site: a load of the game's dt", target == 0x149EDF8);
        Check("site: into the register the hook changes", reg == s.reg);
        Check("site: the hook after the load", s.hook >= s.check + static_cast<uintptr_t>(length));
        if (s.check2) {
            Check("site: the second bytes are the hook's", s.check2 == s.hook);
        } else {
            Check("site: the hook inside the checked bytes", s.hook < s.check + 16);
        }
        entries += Entry(s.role) ? 1 : 0;
    }
    Check("sites: two entries (states 2 and 3)", entries == 2);
    Check("sites: state 3's entry is the second (the later reads wait for it)",
          kSites[1].role == Role::Flight3);
    // The flight's own: xmm6 kept from +0xC213E1 to the hook (`movaps xmm1, xmm6` right after).
    Check("site: state 2's hook passes xmm6 on", kSites[0].bytes2[4] == 0x0F &&
                                                     kSites[0].bytes2[5] == 0x28 &&
                                                     kSites[0].bytes2[6] == 0xCE);
    Check("site: state 3's hook passes xmm6 on", kSites[1].bytes2[4] == 0x0F &&
                                                     kSites[1].bytes2[5] == 0x28 &&
                                                     kSites[1].bytes2[6] == 0xCE);
    for (int i = 0; i < kSiteCount; ++i) {
        for (int j = i + 1; j < kSiteCount; ++j) {
            Check("sites: each its own place", kSites[i].hook != kSites[j].hook);
        }
    }
}

In Focus(float dt) {
    In in;
    in.on = true;
    in.real = 10.0f;
    in.jins = true;
    in.onFoot = true;
    in.dt = dt;
    in.gameDt = dt;
    in.realDt = dt * 10.0f;
    return in;
}

void TestPlan() {
    const float dt = 0.00111f;  // 90 Hz x 0.1
    Plan p = PlanDt(Focus(dt));
    Check("plan: in the focus, his real time", p.gate == Gate::Scaled && Near(p.dt, dt * 10.0f));
    Check("plan: the time he gained", Near(p.gained, dt * 9.0f));
    In in = Focus(dt);
    in.on = false;
    p = PlanDt(in);
    Check("plan: no focus, left", p.gate == Gate::NoFocus && p.dt == dt && p.gained == 0.0f);
    in = Focus(dt);
    in.real = 1.0f;
    Check("plan: x1, left", PlanDt(in).gate == Gate::NoFocus);
    in = Focus(dt);
    in.jins = false;
    Check("plan: another person's jump, left", PlanDt(in).gate == Gate::NotJin);
    in = Focus(dt);
    in.onFoot = false;
    Check("plan: riding or climbing, left", PlanDt(in).gate == Gate::NotFoot);
    in = Focus(dt);
    in.pair = true;
    Check("plan: a pair, left", PlanDt(in).gate == Gate::Pair);
    in = Focus(dt);
    in.gameDt = dt * 2.0f;
    Check("plan: not the game's dt as loaded, left", PlanDt(in).gate == Gate::NotGame);
    in = Focus(0.0f);
    Check("plan: a paused frame, left", PlanDt(in).dt == 0.0f);
    in = Focus(dt);
    in.real = NAN;
    Check("plan: a bad clock, left", PlanDt(in).dt == dt);
}

void TestHisDt() {
    Check("his dt: x real", Near(HisDt(0.001f, 10.0f, 0.01f), 0.01f));
    Check("his dt: never over 3 real dts", Near(HisDt(0.02f, 10.0f, 0.011f), 0.033f));
    Check("his dt: never over 0.1 s", Near(HisDt(0.05f, 10.0f, 1.0f), 0.1f));
    Check("his dt: never under the game's", HisDt(0.2f, 10.0f, 1.0f) == 0.2f);
    Check("his dt: the real factor capped", Near(HisDt(0.001f, 100.0f, 1.0f), 0.001f * kRealMost));
    Check("his dt: x1 is the game's", HisDt(0.004f, 1.0f, 0.01f) == 0.004f);
    Check("his dt: NaN dt left", std::isnan(HisDt(NAN, 10.0f, 0.01f)));
}

void TestShift() {
    Shift s;
    const uintptr_t skill = 0x123450000ull;
    int32_t start = 1000, state = 1100;
    // 10 updates of 0.003 s gained: 43.2 ticks in all, 0.2 carried.
    int32_t total = 0;
    for (int i = 0; i < 10; ++i) {
        const int32_t t = s.Take(skill, start, 0.003f);
        Check("shift: never negative", t >= 0);
        start = Moved(start, t);
        state = Moved(state, t);
        total += t;
    }
    Check("shift: whole ticks of the time he gained", total == 43);
    Check("shift: both clocks moved alike", start == 1000 - 43 && state == 1100 - 43);
    Check("shift: the rest carried", Near(s.carry(), 0.2f, 1e-3f));
    // A new jump (its start is not where this one left it): from nothing.
    const int32_t t = s.Take(skill, 5000, 0.0001f);
    Check("shift: a new jump starts again", t == 0 && Near(s.carry(), 0.144f, 1e-3f));
    s.Reset();
    Check("shift: another skill starts again", s.Take(skill + 8, 5000, 0.5f) == 720);
    Check("shift: nothing gained, nothing moved", s.Take(skill + 8, 5000 - 720, 0.0f) == 0);
    Check("shift: a huge gain (a hitch) moves nothing", s.Take(skill + 8, 5000 - 720, 5.0f) == 0);
    Check("shift: NaN moves nothing", s.Take(skill + 8, 5000 - 720, NAN) == 0);
    Check("moved: \"no start\" kept", Moved(kNoStart, 50) == kNoStart);
    Check("moved: by the ticks", Moved(200, 50) == 150);
    Check("moved: no ticks, the same", Moved(200, 0) == 200);
}

// The jump the fix is for: the game's step (+0xC1B450, p += (v + g dt/2) dt, v += g dt) for
// `seconds` of real time at 90 Hz, the world at `scale`, the dt the game's or his.
float Apex(float scale, bool his, float seconds) {
    const float realDt = 1.0f / 90.0f;
    const float g = -980.0f;
    float z = 0.0f, v = 600.0f * std::sqrt(2.5f), top = 0.0f;
    for (float t = 0.0f; t < seconds; t += realDt) {
        In in = Focus(realDt * scale);
        in.real = 1.0f / scale;
        in.realDt = realDt;
        in.on = scale < 1.0f;
        const float dt = his ? PlanDt(in).dt : realDt * scale;
        z += (v + g * dt * 0.5f) * dt;
        v += g * dt;
        if (z > top) top = z;
    }
    return top;
}

void TestPhysics() {
    const float normal = Apex(1.0f, false, 1.0f);
    const float slowed = Apex(0.1f, false, 1.0f);
    const float fixed = Apex(0.1f, true, 1.0f);
    Check("physics: the plain jump's top at normal time (the big jump, about 4.6 m)",
          normal > 400.0f && normal < 500.0f);
    Check("physics: before the fix, in 1 real s the slowed jump is far lower (it hangs)",
          slowed < normal * 0.5f);
    Check("physics: with his dt, as high in the same real time", Near(fixed, normal, 1.0f));
}

}  // namespace

int main() {
    TestSites();
    TestPlan();
    TestHisDt();
    TestShift();
    TestPhysics();
    std::printf("jump_clock_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
