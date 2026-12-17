// Offline checks for Tsukumo (src/game/Tsukumo.h): tsukumo.txt, the ring's strikes and its end, the
// orbit and the kunai's frame, who the next one goes at (looked at, nearest, never behind a wall),
// how the ring keeps clear of the hands and the view, the carrier.
//
//   build\bin\tsukumo_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "core/ShippedDefaults.h"
#include "game/Tsukumo.h"
#include "render/GadgetMeshData.h"

namespace tk = tsv::tsukumo;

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
bool Near(float a, float b, float within = 1.0e-3f) { return std::fabs(a - b) <= within; }

void TestFile() {
    const tk::Config d = tk::Parse("");
    Check("file: the defaults", d.on && d.kunai == 3 && d.lifeS == 30.0f && d.strikes == 9 && Near(d.everyS, 1.2f) &&
                                    d.rangeCm == 700.0f && !d.unaware && !d.own && d.badLines == 0);
    const tk::Config c = tk::Parse("kunai 5 life 12\ngaze 25\nclear 0\ndamage 1\ncarrier own\nunaware\n");
    Check("file: words", c.kunai == 5 && c.lifeS == 12.0f && c.gazeDeg == 25.0f && c.clear == 0.0f && c.damage == 1.0f &&
                             c.own && c.unaware && c.badLines == 0);
    const tk::Config bad = tk::Parse("off\nkunai 12\nevery 0.1\n");
    Check("file: bad words kept out", !bad.on && bad.kunai == 3 && Near(bad.everyS, 1.2f) && bad.badLines == 2);
    bool shipped = false;
    for (const auto& def : tsv::shipped::All()) {
        if (std::wstring(def.file) == L"tsukumo.txt") shipped = tk::Parse(def.text).on;
    }
    Check("shipped: tsukumo.txt, the defaults", shipped);
}

void TestNumbers() {
    tk::Config c;
    const tk::Numbers one = tk::NumbersFor(c, false), two = tk::NumbersFor(c, true);
    Check("numbers: one hand 3 and 9", one.kunai == 3 && one.strikes == 9 && one.lifeS == 30.0f);
    Check("numbers: two hands 5, 15 and 50 s", two.kunai == 5 && two.strikes == 15 && Near(two.lifeS, 50.0f, 0.01f));
    c.rank = 2;
    const tk::Numbers ii = tk::NumbersFor(c, false), both = tk::NumbersFor(c, true);
    Check("numbers: II 5, the most 7, faster", ii.kunai == 5 && both.kunai == 7 && Near(ii.everyS, 0.8f));
}

void TestRing() {
    tk::Numbers n;
    n.strikes = 4;
    tk::Ring r;
    r.Start(n, 0.0);
    int sent = 0, last = -1;
    bool oneByOne = true, again = false;
    double lastAt = -10.0, ended = -1.0;
    double back[tk::kMostKunai];
    for (double& b : back) b = -1.0;
    for (double t = 0.01; t < 20.0; t += 0.01) {
        for (int i = 0; i < tk::kMostKunai; ++i) {
            if (back[i] > 0.0 && t >= back[i]) {
                r.Landed(i, t, i != 1);
                back[i] = -1.0;
            }
        }
        const tk::RingStep s = r.Update(t, true);
        if (s.ended != tk::End::None) {
            Check("ring: ends with its strikes", s.ended == tk::End::Strikes);
            ended = t;
            break;
        }
        if (s.launch) {
            oneByOne = oneByOne && t - lastAt >= n.everyS - 1e-6;
            again = again || s.index == last;
            r.Launched(s.index, t);
            back[s.index] = t + 0.3;
            lastAt = t;
            last = s.index;
            ++sent;
        }
    }
    Check("ring: one by one, each `every` s, never the same twice running", sent == 4 && oneByOne && !again);
    Check("ring: over after the last reforms", ended > 0.0 && !r.up() && r.made() == 4 && r.hits() == 3);
    tk::Ring idle;
    idle.Start(n, 0.0);
    Check("ring: nobody in reach, none sent", !idle.Update(5.0, false).launch && idle.InRing() == 3);
    Check("ring: ends with its time", idle.Update(30.0, true).ended == tk::End::Time);
    tk::Ring fail;
    fail.Start(n, 0.0);
    fail.Launched(0, 1.0);
    fail.Start(n, 2.0);  // renewed while one flies
    fail.Landed(-1, 2.1, true);
    Check("ring: a strike of the ring before it counts for nothing", fail.InRing() == 3 && fail.hits() == 0 && fail.strikesLeft() == 4);
}

void TestOrbit() {
    const float c[3] = {0, 0, 120};
    float a[3], t[3], b[3];
    tk::OrbitPlace(0, 3, 0.4f, c, 60.0f, a, t);
    tk::OrbitPlace(1, 3, 0.4f, c, 60.0f, b, t);
    Check("orbit: at its radius, spread", Near(std::hypot(a[0], a[1]), 60.0f, 0.01f) &&
                                              Near(std::hypot(a[0] - b[0], a[1] - b[1]), 60.0f * std::sqrt(3.0f), 0.1f));
    float x[3], y[3], z[3];
    const float dir[3] = {0, 1, 0};
    Check("frame: a right-handed one, its blade along the way",
          tk::KunaiFrame(dir, 0.0f, x, y, z) && Near(z[1], 1.0f) && Near(x[2], 1.0f) &&
              Near(x[1] * y[2] - x[2] * y[1], z[0]) && Near(x[2] * y[0] - x[0] * y[2], z[1]));
    const float zero[3] = {0, 0, 0};
    Check("frame: none for no line", !tk::KunaiFrame(zero, 0.0f, x, y, z));
    Check("meshes: room for the whole ring", tsv::gadgetmesh::kMostShown >= 64 + tk::kMostKunai);
}

tk::Foe At(uintptr_t who, float x, float y, bool aware = true) {
    tk::Foe f;
    f.who = who;
    f.chest[0] = x, f.chest[1] = y, f.chest[2] = 130.0f;
    f.aware = aware;
    return f;
}

void TestPick() {
    const float eye[3] = {0, 0, 165}, from[3] = {0, 0, 120}, ahead[3] = {1, 0, 0}, away[3] = {-1, 0, 0};
    tk::Foe foes[4] = {At(1, 0, 200), At(2, 500, 20), At(3, 100, 100, false), At(4, 300, -900)};
    const auto pick = [&](const float* view, const uintptr_t* taken, int n, bool unaware = false) {
        return tk::PickTarget(foes, 4, from, 700.0f, unaware, taken, n, eye, view, 15.0f);
    };
    Check("who: the one looked at, though another is nearer", pick(ahead, nullptr, 0).index == 1 && pick(ahead, nullptr, 0).looked);
    Check("who: else the nearest who fights you", pick(away, nullptr, 0).index == 0 && !pick(away, nullptr, 0).looked);
    Check("who: never one who has not seen you", pick(away, nullptr, 0).inReach == 2 && pick(away, nullptr, 0, true).index == 2);
    const uintptr_t first[1] = {1};
    Check("who: not the one a kunai already flies at", pick(away, first, 1).index == 1);
    const uintptr_t both[2] = {1, 2};
    Check("who: all taken, the nearest again", pick(away, both, 2).index == 0 && pick(away, both, 2).shared);
    foes[1].blocked = true;
    Check("who: never behind a wall, looked at or not", pick(ahead, nullptr, 0).index == 0 && pick(ahead, nullptr, 0).blocked == 1);
    foes[0].down = true;
    Check("who: nobody left", pick(ahead, nullptr, 0).index == -1);
}

void TestClear() {
    const float eye[3] = {0, 0, 165}, level[3] = {1, 0, 0}, down[3] = {0.8f, 0, -0.6f};
    const float front[3] = {60, 0, 120}, behind[3] = {-60, 0, 120};
    const float hands[2][3] = {{60, 5, 120}, {30, -40, 100}};
    const bool none[2] = {false, false}, left[2] = {true, false};
    Check("clear: looking level, the ring stands under the view", tk::Clear(front, eye, level, hands, none, 1.0f) == 1.0f);
    Check("clear: looking down, the one in front is gone", tk::Clear(front, eye, down, hands, none, 1.0f) == 0.0f);
    Check("clear: the one behind stays", tk::Clear(behind, eye, down, hands, none, 1.0f) == 1.0f);
    Check("clear: gone at a hand", tk::Clear(front, eye, level, hands, left, 1.0f) == 0.0f);
    Check("clear: 0 is none of it", tk::Clear(front, eye, down, hands, left, 0.0f) == 1.0f);
}

void TestCarrier() {
    Check("carrier: the spirit kunai, else the plain one",
          tk::Carrier([](int) { return 1; }) == tk::kAmmoDaggerSpirit &&
              tk::Carrier([](int a) { return a == tk::kAmmoDagger ? 1 : 0; }) == tk::kAmmoDagger);
    Check("carrier: none loaded, the mod's own", tk::Carrier([](int) { return 0; }) == -1);
}

}  // namespace

int main() {
    TestFile();
    TestNumbers();
    TestRing();
    TestOrbit();
    TestPick();
    TestClear();
    TestCarrier();
    std::printf("tsukumo_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
