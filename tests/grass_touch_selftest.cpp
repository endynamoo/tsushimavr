// Offline checks for grass touch (src/game/GrassTouch.h): grass_touch.txt, the shapes, the cells of
// the game's displacement map, the pushes, the grass's own time, and the read-back proof.

#include "game/GrassTouch.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace tsv::grasstouch;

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

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
bool NearV(V3 a, V3 b, float eps = 1e-3f) {
    return Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps);
}
}  // namespace

int main() {
    // --- grass_touch.txt ---
    {
        const Settings s = Parse("", false);
        Check("defaults: on", s.on && !s.probe && !s.file);
        Check("defaults: body and hands on", s.body && s.hands);
        Check("defaults: radii 30 and 6", s.bodyRadius == 30.0f && s.handRadius == 6.0f);
        Check("defaults: strength 1, no effect", s.strength == 1.0f && s.effects == 0);
    }
    {
        const Settings s = Parse("body 40\nhands 8 strength 2\neffect 21012EED06B74C32\n");
        Check("parse: body 40", s.bodyRadius == 40.0f);
        Check("parse: hands 8", s.handRadius == 8.0f);
        Check("parse: strength 2", s.strength == 2.0f);
        Check("parse: one effect", s.effects == 1 && s.effect[0] == 0x21012EED06B74C32ull);
        Check("parse: file", s.file);
    }
    {
        const Settings s = Parse("OFF\nPROBE\nbody off hands off\n");
        Check("parse: off (any case)", !s.on);
        Check("parse: probe", s.probe);
        Check("parse: body off", !s.body);
        Check("parse: hands off", !s.hands);
    }
    {
        const Settings s = Parse("body 99 hands 1 strength 9 strength nan\n# body 20\n");
        Check("parse: out of range body ignored", s.bodyRadius == kDefaultBody);
        Check("parse: out of range hands ignored", s.handRadius == kDefaultHands);
        Check("parse: out of range strength ignored", s.strength == 1.0f);
    }
    {
        const Settings s =
            Parse("effect 1 effect 2 effect 1 effect 3 effect 4 effect 5 effect zz effect 0\n");
        Check("parse: effects kept once, at most four", s.effects == 4);
        Check("parse: effects in order", s.effect[0] == 1 && s.effect[3] == 4);
        Check("parse: 0 and junk not effects", Parse("effect 0 effect zz").effects == 0);
        Check("parse: -1 not an effect", Parse("effect FFFFFFFFFFFFFFFF").effects == 0);
    }
    {
        // The psys by name: hashed as the game does (lower case, h * 101 + c).
        Check("names: grass_displacement's hash (core_common.sprig)",
              tsv::fxcat::NameHash("grass_displacement") == 0x7A8D3E8B2642E9B8ull);
        Check("names: PsysGrassDisplacement's hash",
              tsv::fxcat::NameHash("PsysGrassDisplacement") == 0xA2D879AFCF107020ull);
        const Settings s = Parse("effect Grass_Displacement effect psysgrassdisplacement\n");
        Check("parse: names hashed (any case)",
              s.effects == 2 && s.effect[0] == 0x7A8D3E8B2642E9B8ull &&
                  s.effect[1] == 0xA2D879AFCF107020ull);
        Check("parse: a short or odd word is not a name",
              Parse("effect zz effect grass! effect ffffff_ effect grass-touch").effects == 1);
        Check("parse: a hex-looking word stays hex", Parse("effect abcdef").effect[0] == 0xABCDEF);
        Check("defaults: grass_displacement tried first",
              kDefaultNameCount >= 2 && std::string(kDefaultNames[0]) == "grass_displacement");
    }
    Check("parse: off then on", Parse("off on").on);
    Check("same: equal", Same(Parse("body 40"), Parse("body 40")));
    Check("same: a radius differs", !Same(Parse("body 40"), Parse("body 41")));
    Check("same: the blade differs", !Same(Parse("blade 4"), Parse("blade off")));
    {
        const Settings s = Parse("blade 5 test\nlow 80");
        Check("parse: blade 5", s.blade && s.bladeRadius == 5.0f);
        Check("parse: test", s.test);
        Check("parse: low 80", s.low == 80.0f);
        Check("parse: blade off", !Parse("blade off").blade);
        Check("parse: low off", Parse("low off").low == 0.0f);
        const Settings d = Parse("", false);
        Check("defaults: blades on at 3 cm, no test", d.blade && d.bladeRadius == 3.0f && !d.test);
    }

    // --- the shapes ---
    const V3 root{1000.0f, 2000.0f, 300.0f};
    {
        const Capsule b = BodyCapsule(root, {0.0f, 1.0f, 0.0f}, 30.0f);
        Check("body: upright from the ground", NearV(b.a, root) && Near(b.b.z - b.a.z, kBodyTop));
        Check("body: never gated by height, pushes ahead in its middle",
              !b.gated && NearV(b.out, {0, 1, 0}));
        ArmJoints j;
        j.known[0] = j.known[1] = true;
        j.elbow[0] = {1020, 2000, 400};
        j.wrist[0] = {1045, 2000, 390};
        j.tip[0] = {1063, 2000, 385};
        j.elbow[1] = {980, 2000, 400};
        j.wrist[1] = {980, 2000, 320};  // 80 cm: no forearm
        j.tip[1] = {980, 2000, 300};
        Capsule c[4];
        const int n = ArmCapsules(j, root, 6.0f, c, 4);
        Check("arms: the plausible arm only", n == 2 && c[0].part == kLeftForearm &&
                                                   c[1].part == kLeftHand);
        Check("arms: gated, pushing away from the body",
              c[0].gated && c[1].gated && NearV(c[1].out, {1, 0, 0}));
        Capsule blade;
        Check("blade: 70 cm taken", BladeCapsule(kBlade, {0, 0, 0}, {70, 0, 0}, root, 3.0f, &blade) &&
                                        blade.gated && blade.part == kBlade);
        Check("blade: none of no length, of 5 m, or of NAN",
              !BladeCapsule(kBlade, {0, 0, 0}, {0, 0, 0}, root, 3.0f, &blade) &&
                  !BladeCapsule(kBlade, {0, 0, 0}, {500, 0, 0}, root, 3.0f, &blade) &&
                  !BladeCapsule(kBlade, {NAN, 0, 0}, {70, 0, 0}, root, 3.0f, &blade));
    }

    // --- the map's cells, as the game's shaders place them ---
    {
        // The grass reads u = (x - cx) / 10000 + 0.5, v = 0.5 - (y - cy) / 10000 [static].
        const float cx = 12 * kCell, cy = -7 * kCell;
        bool same = true;
        for (const V3 p : {V3{10, 10, 0}, V3{480, -200, 0}, V3{-3000, 2510, 0}, V3{5010, -4500, 0}}) {
            int column = -1, row = -1;
            const bool in = Texel(CellOf(p.x), CellOf(p.y), cx, cy, &column, &row);
            const int u = static_cast<int>(std::floor(((p.x - cx) / 10000.0f + 0.5f) * 256.0f));
            const int v = static_cast<int>(std::floor((0.5f - (p.y - cy) / 10000.0f) * 256.0f));
            same = same && in && column == u && row == v;
        }
        Check("map: a place's cell is the texel the grass there reads", same);
        int c = 0, r = 0;
        Check("map: outside is refused", !Texel(CellOf(cx + 5100.0f), 0, cx, cy, &c, &r) &&
                                             !Texel(0, CellOf(cy - 5100.0f), cx, cy, &c, &r));
        Check("map: 256 cells are 100 m", Near(kCell * kMapCells, 10000.0f));
        Check("map: the game's centres are on corners", OnCellCorner(cx, cy) && OnCellCorner(0, 0) &&
                                                            OnCellCorner(400000.0f, -312500.0f));
        Check("map: others are not", !OnCellCorner(cx + 10.0f, cy) && !OnCellCorner(NAN, cy));
        // The map moves by whole cells: the same world cell, the same push, one column over.
        int c2 = 0, r2 = 0;
        Texel(3, 4, cx, cy, &c, &r);
        Texel(3, 4, cx + kCell, cy - kCell, &c2, &r2);
        Check("map: a moved map moves the texel, not the place", c2 == c - 1 && r2 == r - 1);
    }

    // --- the pushes ---
    Check("falloff: full to the radius + 10, none at + 50",
          Near(Falloff(40.0f, 30.0f), 1.0f) && Near(Falloff(80.0f, 30.0f), 0.0f) &&
              Falloff(60.0f, 30.0f) > 0.2f && Falloff(60.0f, 30.0f) < 0.8f);
    Check("weight: full when low, half at low, none above",
          Near(Weight(50.0f, 110.0f), 1.0f) && Near(Weight(110.0f, 110.0f), 0.5f) &&
              Near(Weight(126.0f, 110.0f), 0.0f) && Near(Weight(500.0f, 0.0f), 1.0f) &&
              Near(Weight(NAN, 110.0f), 0.0f));
    {
        // The body wherever it stands in a cell: the grass round it leans away from it.
        bool away = true, felt = true, still = true;
        for (int i = 0; i < 16; ++i) {
            const V3 at{1000.0f + static_cast<float>(i) * 11.3f, 2000.0f - static_cast<float>(i) * 7.7f,
                        300.0f};
            Grid g = WindowAt(at);
            AddShape(BodyCapsule(at, {1, 0, 0}, 30.0f), at.z, 110.0f, 1.0f, g);
            const Cells cells = Written(g);
            for (int k = 0; k < 8; ++k) {
                const float a = static_cast<float>(k) * 0.785398f;
                const float ux = std::cos(a), uy = std::sin(a);
                const Push p = ReadAt(cells, at.x + ux * 50.0f, at.y + uy * 50.0f);
                away = away && p.x * ux + p.y * uy > 0.8f * Size(p);
                felt = felt && Size(p) > 0.6f;
                still = still && Size(ReadAt(cells, at.x + ux * 190.0f, at.y + uy * 190.0f)) < 0.01f;
            }
        }
        Check("body: grass 50 cm away leans away from it, from any place in a cell", away);
        Check("body: and is pushed more than the game's own camera push (0.4)", felt);
        Check("body: grass 190 cm away is not touched", still);
    }
    {
        Capsule hand;
        hand.part = kRightHand;
        hand.a = {1060, 2000, 340};
        hand.b = {1078, 2000, 335};
        hand.radius = 6.0f;
        hand.gated = true;
        Grid low = WindowAt(root), high = WindowAt(root), twice = WindowAt(root);
        Check("hand: low, it pushes", AddShape(hand, 300.0f, 110.0f, 1.0f, low) > 2.0f);
        Check("hand: the strength scales it",
              Near(AddShape(hand, 300.0f, 110.0f, 2.0f, twice), 2.0f * kArmPush, 0.2f));
        Capsule up = hand;
        up.a.z = up.b.z = 450.0f;
        Check("hand: 150 cm up, it does not", AddShape(up, 300.0f, 110.0f, 1.0f, high) == 0.0f &&
                                                  Written(high).count == 0);
        Check("hand: 150 cm up with low off, it does",
              AddShape(up, 300.0f, 0.0f, 1.0f, high) > 2.0f);
        // However the hand sits in the cells, the grass at it is pushed.
        bool always = true;
        for (int i = 0; i < 40; ++i) {
            Capsule h = hand;
            h.a.x += static_cast<float>(i) * 2.0f;
            h.b.x += static_cast<float>(i) * 2.0f;
            h.a.y = h.b.y = 2000.0f + static_cast<float>(i) * 3.1f;
            Grid g = WindowAt(root);
            AddShape(h, 300.0f, 110.0f, 1.0f, g);
            always = always && Size(ReadAt(Written(g), h.b.x, h.b.y)) > 0.5f;
        }
        Check("hand: at any place in the cells the grass at it is pushed", always);
    }
    {
        // A blade held tip down: only its low end pushes.
        Capsule blade;
        BladeCapsule(kBlade, {1060, 2000, 450}, {1120, 2000, 320}, root, 3.0f, &blade);
        Grid g = WindowAt(root);
        AddShape(blade, 300.0f, 110.0f, 1.0f, g);
        const Cells cells = Written(g);
        Check("blade: its low tip pushes, its high hilt does not",
              Size(ReadAt(cells, 1120, 2000)) > 0.8f && Size(ReadAt(cells, 1020, 2000)) < 0.25f);
    }
    {
        Grid g = WindowAt(root);
        Capsule far_ = BodyCapsule({9000, 9000, 300}, {1, 0, 0}, 30.0f);
        Check("window: a shape far away writes nothing",
              AddShape(far_, 300.0f, 110.0f, 1.0f, g) == 0.0f && Written(g).count == 0);
        Capsule bad = BodyCapsule({NAN, 0, 0}, {1, 0, 0}, 30.0f);
        Check("window: NAN writes nothing", AddShape(bad, 300.0f, 110.0f, 1.0f, g) == 0.0f);
        g.cell[0] = {NAN, 1.0f};
        g.cell[1] = {30.0f, 40.0f};
        Limit(g);
        Check("limit: NAN dropped, a long push cut", Size(g.cell[0]) == 0.0f &&
                                                         Near(Size(g.cell[1]), kMostPush));
        TestDisc(root, g);
        const Cells cells = Written(g);
        Check("test: the grass at 2 m is laid to +x, at 4 m not",
              Near(ReadAt(cells, root.x, root.y + 200.0f).x, kTestPush, 0.5f) &&
                  Size(ReadAt(cells, root.x + 400.0f, root.y)) < 0.01f);
    }

    // --- the grass's own time ---
    {
        Grid want = WindowAt(root), now;
        AddShape(BodyCapsule(root, {1, 0, 0}, 30.0f), root.z, 110.0f, 1.0f, want);
        Settle(now, want, kStale);
        const Push at0 = ReadAt(Written(now), root.x + 50.0f, root.y);
        Check("time: the first tick is there at once", Size(at0) > 0.6f);
        // The player walks 3 cells on: the place left behind comes back up within a second.
        V3 on = root;
        on.x += 3.0f * kCell + 80.0f;
        Grid next = WindowAt(on);
        AddShape(BodyCapsule(on, {1, 0, 0}, 30.0f), on.z, 110.0f, 1.0f, next);
        Settle(now, next, 1.0f / 72.0f);
        const float left = Size(ReadAt(Written(now), root.x - 50.0f, root.y));
        Check("time: a place left is still down a tick later, in its own place", left > 0.5f);
        for (int i = 0; i < 72; ++i) Settle(now, next, 1.0f / 72.0f);
        Check("time: and up again a second later",
              Size(ReadAt(Written(now), root.x - 50.0f, root.y)) < 0.1f);
        Check("time: the new place is down", Size(ReadAt(Written(now), on.x + 50.0f, on.y)) > 0.6f);
        Grid none = WindowAt(on);
        for (int i = 0; i < 400; ++i) Settle(now, none, 1.0f / 72.0f);
        Check("time: nothing pushed, nothing written in the end", Written(now).count == 0);
    }

    // --- the proof ---
    Check("half: 1, -2, 0.5, 0, the smallest",
          FromHalf(0x3C00) == 1.0f && FromHalf(0xC000) == -2.0f && FromHalf(0x3800) == 0.5f &&
              FromHalf(0) == 0.0f && Near(FromHalf(1), 5.96e-8f, 1e-9f) && std::isnan(FromHalf(0x7E00)));
    {
        static uint16_t map[kMapCells * kMapCells * 2] = {};
        Cells cells;
        cells.count = 2;
        cells.cell[0] = {3, 4, {1.0f, -2.0f}};
        cells.cell[1] = {5, 4, {0.5f, 0.0f}};
        int c = 0, r = 0;
        Texel(3, 4, 0, 0, &c, &r);
        map[(r * kMapCells + c) * 2] = 0x3C00;
        map[(r * kMapCells + c) * 2 + 1] = 0xC000;
        Proof p = Compare(cells, 0, 0, map);
        Check("proof: one of two held", p.written == 2 && p.held == 1 && p.strangers == 0 &&
                                            Near(p.worst, 0.5f));
        Texel(5, 4, 0, 0, &c, &r);
        map[(r * kMapCells + c) * 2] = 0x3800;
        map[0] = 0x3C00;
        p = Compare(cells, 0, 0, map);
        Check("proof: both held, one stranger", p.held == 2 && p.strangers == 1 && p.worst == 0.0f);
    }

    std::printf("grass_touch_selftest: %d/%d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
