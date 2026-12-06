// Offline checks for quiver_mesh.txt (src/game/QuiverMesh.h): the file, the half bow's arrow
// kind found through the inventory's equipped-ammo setter (this build's bytes and a moved
// copy), the arrows drawn for a count, none left, the game's quiver moved so its mouth is on
// the grab spot (and put back), and the drawn arrows' places. Also the grips: none left takes
// nothing (BowGrips.h Refusal::Empty).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "game/BowGrips.h"
#include "game/GadgetCounts.h"
#include "game/InfiniteArrows.h"
#include "game/QuiverMesh.h"
#include "render/GadgetMeshData.h"

using namespace tsv::quivermesh;
namespace gc = tsv::gadgetcounts;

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

bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

// Build v1053.9.1110.1020, copied from GhostOfTsushima.exe.
// +0x52C780, the inventory's equipped-ammo setter, through `cmp ebp, [r14+rcx]`.
constexpr uint8_t kSetter[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
    0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x4C,
    0x63, 0xF2, 0x48, 0x8D, 0x0D, 0x29, 0x58, 0x9A, 0x01, 0x41, 0x8B, 0xE8, 0xE8, 0xB1, 0xE1,
    0x06, 0x00, 0x84, 0xC0, 0x74, 0x13, 0x48, 0x8D, 0x8B, 0x60, 0x31, 0x00, 0x00, 0x48, 0x8B,
    0xF1, 0x48, 0x8D, 0xBB, 0x70, 0x0E, 0x00, 0x00, 0xEB, 0x11, 0x48, 0x8D, 0x8B, 0x70, 0x0E,
    0x00, 0x00, 0x48, 0x8B, 0xF9, 0x48, 0x8D, 0xB3, 0x60, 0x31, 0x00, 0x00, 0x4E, 0x8D, 0x34,
    0xB5, 0x80, 0x00, 0x00, 0x00, 0x41, 0x3B, 0x2C, 0x0E,
};
// +0x59A960, the first save-slot test (byte +0x1D865F8 == 1)
constexpr uint8_t kTestOne[] = {0x80, 0x3D, 0x91, 0xBC, 0x7E, 0x01, 0x01, 0x0F, 0x94, 0xC0, 0xC3};

struct Image {
    std::map<uint32_t, std::vector<uint8_t>> pieces;
    void Put(uint32_t rva, const uint8_t* bytes, size_t size) {
        pieces[rva] = std::vector<uint8_t>(bytes, bytes + size);
    }
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const auto& [start, bytes] : pieces) {
            if (rva >= start && rva + size <= start + bytes.size()) {
                return bytes.data() + (rva - start);
            }
        }
        return nullptr;
    }
};

// The count path as GadgetCounts.h finds it on this build (gadget_counts_selftest checks it).
gc::Path CountsHere() {
    gc::Path p;
    p.found = true;
    p.countGet = 0x8E3B80;
    p.inventoryArg = tsv::infinitearrows::kInventory + 0x28;
    p.bankGet = 0x523B70;
    p.slotByte = tsv::infinitearrows::kBankByte;
    p.slotValue[0] = 1;
    p.slotValue[1] = 2;
    p.bank[0] = 0x2F18;
    p.bank[1] = 0x4AB8;
    p.bank[2] = 0xC28;
    p.countDisp = 8;
    return p;
}

bool FollowIn(const Image& image, uint32_t at, const gc::Path& counts, EquipPath& out) {
    return FollowEquip(at, [&](uint32_t rva, size_t size) { return image.At(rva, size); }, counts,
                       out);
}

void TestFile() {
    const Settings none = Parse(false, "");
    Check("file: off without it", !none.on);
    const Settings empty = Parse(true, "");
    Check("file: on, empty: the defaults", empty.on && empty.move && Near(empty.mouth, 17.0f) &&
                                               empty.arrows == 6 && Near(empty.lift, 0.0f));
    const Settings all = Parse(true, "move 0\nmouth 12.5  # nearer\narrows 9\nlift -3\n");
    Check("file: every name", all.on && !all.move && Near(all.mouth, 12.5f) && all.arrows == 9 &&
                                  Near(all.lift, -3.0f));
    Check("file: off 1", !Parse(true, "off 1\n").on && Parse(true, "off 0\n").on);
    const Settings wild = Parse(true, "mouth 500\narrows 40\nlift 99\nnonsense 3\nmouth\n");
    Check("file: out of range keeps the default",
          Near(wild.mouth, 17.0f) && wild.arrows == 6 && Near(wild.lift, 0.0f));
    Check("file: arrows 0 draws none", Parse(true, "arrows 0").arrows == 0);
    Check("file: a comment line", Parse(true, "# arrows 2\n").arrows == 6);
}

void TestThisBuild() {
    Check("size: the pattern is as long as the code", sizeof(kSetter) == kEquipSetSize);
    Image image;
    image.Put(kEquipSet, kSetter, sizeof(kSetter));
    image.Put(0x59A960, kTestOne, sizeof(kTestOne));
    EquipPath path;
    Check("this build: found", FollowIn(image, kEquipSet, CountsHere(), path) && path.found);
    Check("this build: its test reads the count path's byte",
          path.slotByte == tsv::infinitearrows::kBankByte && path.slotValue == 1);
    Check("this build: the banks", path.bankTrue == 0x3160 && path.bankElse == 0xE70);
    Check("this build: the table", path.table == 0x80);
    Check("this build: the inventory", path.inventory == tsv::infinitearrows::kInventory);
    Check("this build: the half bow's arrow kind, byte 0",
          EquippedAt(path, 0, kHalfBow) == 0x1CF52B0 + 0xE70 + 0x80 + 307 * 4);
    Check("this build: with the byte 1", EquippedAt(path, 1, kHalfBow) == 0x1CF52B0 + 0x3160 +
                                                                             0x80 + 307 * 4);
    Check("this build: the byte 2 is not the test's", EquippedAt(path, 2, kHalfBow) ==
                                                         EquippedAt(path, 0, kHalfBow));
    // Not past the save's other dwords: the quick-fire choice is at bank + 0x1934.
    Check("this build: inside the bank, before the quick-fire choice",
          EquippedAt(path, 0, kGearKinds - 1) < 0x1CF52B0 + 0xE70 + 0x1934);
    Check("this build: no gear kind outside the 336",
          EquippedAt(path, 0, -1) == 0 && EquippedAt(path, 0, kGearKinds) == 0);
    Check("not found: nothing", EquippedAt(EquipPath{}, 0, kHalfBow) == 0);

    // Another byte for the test than the count path's: not this path.
    gc::Path other = CountsHere();
    other.slotByte += 4;
    EquipPath not1;
    Check("other byte: not found", !FollowIn(image, kEquipSet, other, not1) && !not1.found);
    EquipPath not2;
    Check("no count path: not found", !FollowIn(image, kEquipSet, gc::Path{}, not2));
    // Other bytes: one changed anywhere a byte is kept.
    int caught = 0, kept = 0;
    gc::Path counts = CountsHere();
    tsv::sigs::Pattern pattern;
    tsv::sigs::Parse(kEquipSetPattern, pattern);
    for (size_t i = 0; i < sizeof(kSetter); ++i) {
        if (!pattern.keep[i]) {
            continue;
        }
        ++kept;
        Image changed = image;
        changed.pieces[kEquipSet][i] ^= 0x40;
        EquipPath p;
        caught += FollowIn(changed, kEquipSet, counts, p) ? 0 : 1;
    }
    Check("other bytes: every kept byte is checked", caught == kept && kept > 60);
    // The two banks swapped round in the other branch: refused.
    Image swapped = image;
    std::memcpy(swapped.pieces[kEquipSet].data() + 73, kSetter + 54, 4);
    EquipPath p;
    Check("the other branch's banks must match", !FollowIn(swapped, kEquipSet, counts, p));
}

void TestMoved() {
    Image image;
    const uint32_t setter = 0x540000, test = 0x5B0000;
    std::vector<uint8_t> code(kSetter, kSetter + sizeof(kSetter));
    const int32_t rel = static_cast<int32_t>(test) - static_cast<int32_t>(setter + 42 + 5);
    std::memcpy(code.data() + 43, &rel, 4);
    image.Put(setter, code.data(), code.size());
    image.Put(test, kTestOne, sizeof(kTestOne));
    // The test's byte moved with the code: rip-relative from its new place.
    std::vector<uint8_t> t(kTestOne, kTestOne + sizeof(kTestOne));
    const uint32_t byte = 0x1D90000;
    const int32_t relByte = static_cast<int32_t>(byte) - static_cast<int32_t>(test + 7);
    std::memcpy(t.data() + 2, &relByte, 4);
    image.Put(test, t.data(), t.size());
    gc::Path counts = CountsHere();
    counts.slotByte = byte;
    EquipPath path;
    Check("moved: found", FollowIn(image, setter, counts, path) && path.slotByte == byte);
}

void TestCounts() {
    Check("kind: the six arrows", ArrowKind(true, 0) == 0 && ArrowKind(true, 5) == 5);
    Check("kind: not an arrow, or not read", ArrowKind(true, 6) == -1 &&
                                                 ArrowKind(true, -1) == -1 &&
                                                 ArrowKind(false, 1) == -1);
    Check("kind: names", std::string(ArrowKindName(1)) == "fire" &&
                             std::string(ArrowKindName(9)) == "not known");
    Check("drawn: as many as he has", Shown(3, 6) == 3 && Shown(1, 6) == 1);
    Check("drawn: at most the file's", Shown(40, 6) == 6 && Shown(40, 12) == 12);
    Check("drawn: none at 0", Shown(0, 6) == 0);
    Check("drawn: not known draws all", Shown(-1, 6) == 6);
    Check("drawn: arrows 0 draws none", Shown(10, 0) == 0 && Shown(-1, 0) == 0);
    Check("empty: none left", Empty(true, 0));
    Check("empty: some, or not known, or off", !Empty(true, 1) && !Empty(true, -1) &&
                                                   !Empty(false, 0));
}

// The joint's matrix: rows X, Y, Z and the place.
void Joint(const float x[3], const float y[3], const float z[3], const float at[3], float m[16]) {
    for (int k = 0; k < 3; ++k) {
        m[k] = x[k];
        m[4 + k] = y[k];
        m[8 + k] = z[k];
        m[12 + k] = at[k];
    }
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
}

// As GetPosition: l.x X + l.y Y + l.z Z + place.
void Place(const float m[16], const float l[3], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = l[0] * m[k] + l[1] * m[4 + k] + l[2] * m[8 + k] + m[12 + k];
    }
}

void TestMove() {
    // Joint 5 turned 90 degrees round Z and somewhere in the world.
    const float x[3] = {0.0f, 1.0f, 0.0f}, y[3] = {-1.0f, 0.0f, 0.0f}, z[3] = {0.0f, 0.0f, 1.0f};
    const float at[3] = {1000.0f, -2000.0f, 95.0f};
    float joint[16];
    Joint(x, y, z, at, joint);
    const float wanted[3] = {990.0f, -1985.0f, 120.0f};
    float local[3];
    Check("local: solved", LocalFor(joint, wanted, local));
    float back[3];
    Place(joint, local, back);
    Check("local: puts it there", Near(back[0], wanted[0]) && Near(back[1], wanted[1]) &&
                                       Near(back[2], wanted[2]));
    // A joint with scale (the game's matrices may carry it).
    const float x2[3] = {0.0f, 1.1f, 0.0f}, y2[3] = {-1.1f, 0.0f, 0.0f}, z2[3] = {0.0f, 0.0f, 1.1f};
    Joint(x2, y2, z2, at, joint);
    Check("local: scaled joint", LocalFor(joint, wanted, local));
    Place(joint, local, back);
    Check("local: scaled, there", Near(back[0], wanted[0]) && Near(back[1], wanted[1]) &&
                                      Near(back[2], wanted[2]));
    const float flat[3] = {0.0f, 0.0f, 0.0f};
    Joint(x, y, flat, at, joint);
    Check("local: a flat joint is refused", !LocalFor(joint, wanted, local));

    // The origin: the mouth `mouth` cm up its axis on the spot.
    const float spot[3] = {-14.0f, -5.0f, 112.0f};
    const float axis[3] = {0.17f, 0.40f, 0.90f};  // bout 155's quiver, not quite unit
    float origin[3];
    Check("origin: found", Origin(spot, axis, 17.0f, origin));
    const float len = Length(axis);
    float mouth[3];
    for (int k = 0; k < 3; ++k) {
        mouth[k] = origin[k] + 17.0f * axis[k] / len;
    }
    Check("origin: the mouth on the spot", Near(mouth[0], spot[0]) && Near(mouth[1], spot[1]) &&
                                               Near(mouth[2], spot[2]));
    Check("origin: below the spot", origin[2] < spot[2] - 14.0f);
    Check("origin: no axis", !Origin(spot, flat, 17.0f, origin));

    // The move's limit.
    const float own[3] = {10.0f, -20.0f, 5.0f};
    const float near[3] = {16.0f, -12.0f, 9.0f};
    const float far[3] = {50.5f, -20.0f, 5.0f};
    Check("limit: a few cm moves", MoveOk(own, near));
    Check("limit: more than 40 cm does not", !MoveOk(own, far));
}

void TestKeeper() {
    Keeper keeper;
    const float own[3] = {1.0f, 2.0f, 3.0f};
    Check("keeper: a new thing is taken", keeper.Seen(0x100, own) && !keeper.wrote());
    const float moved[3] = {4.0f, 5.0f, 6.0f};
    keeper.Wrote(moved);
    Check("keeper: its own kept while ours is there",
          !keeper.Seen(0x100, moved) && keeper.wrote() && Near(keeper.own()[0], 1.0f));
    // The game set it again (a load, other gear): taken as its own.
    const float again[3] = {7.0f, 8.0f, 9.0f};
    Check("keeper: the game's new one taken", keeper.Seen(0x100, again) && !keeper.wrote() &&
                                                  Near(keeper.own()[2], 9.0f));
    Check("keeper: the same again is not new", !keeper.Seen(0x100, again));
    keeper.Wrote(moved);
    Check("keeper: another thing (a load)", keeper.Seen(0x200, own) && !keeper.wrote() &&
                                                keeper.item() == 0x200);
    keeper.Forget();
    Check("keeper: forgotten", keeper.item() == 0 && !keeper.wrote());
}

void TestArrows() {
    const float spot[3] = {-14.0f, -5.0f, 112.0f};
    const float axis[3] = {0.0f, 0.0f, 2.0f};
    const float side[3] = {1.0f, 0.0f, 0.3f};
    Arrow a;
    Check("arrows: none of none", !ArrowAt(0, 0, spot, axis, side, 0.0f, &a));
    Check("arrows: not past the last", !ArrowAt(3, 3, spot, axis, side, 0.0f, &a));
    // One: straight up the quiver, its fletching's foot on the spot.
    Check("arrows: one", ArrowAt(0, 1, spot, axis, side, 0.0f, &a));
    float foot[3];
    for (int k = 0; k < 3; ++k) {
        foot[k] = a.at[k] + kFletchFrom * a.z[k];
    }
    Check("arrows: one, its fletching at the spot",
          Near(foot[0], spot[0]) && Near(foot[1], spot[1]) && Near(foot[2], spot[2]));
    Check("arrows: one, up the quiver", Near(a.z[2], 1.0f));
    Check("arrows: x square to z", Near(a.x[0] * a.z[0] + a.x[1] * a.z[1] + a.x[2] * a.z[2], 0.0f) &&
                                       Near(Length(a.x), 1.0f));
    // Lift raises them along the quiver.
    Check("arrows: lift", ArrowAt(0, 1, spot, axis, side, 4.0f, &a) &&
                              Near(a.at[2] + kFletchFrom * a.z[2], spot[2] + 4.0f));
    // Six: all near the spot, apart from each other, leaning a little.
    float feet[6][3];
    bool close = true, up = true;
    for (int i = 0; i < 6; ++i) {
        Check("arrows: six", ArrowAt(i, 6, spot, axis, side, 0.0f, &a));
        for (int k = 0; k < 3; ++k) {
            feet[i][k] = a.at[k] + kFletchFrom * a.z[k];
        }
        const float d[3] = {feet[i][0] - spot[0], feet[i][1] - spot[1], feet[i][2] - spot[2]};
        close = close && Length(d) <= kSpread + 0.01f;
        up = up && a.z[2] > 0.99f && Near(Length(a.z), 1.0f);
    }
    Check("arrows: six round the spot", close);
    Check("arrows: six leaning under 5 degrees", up);
    float least = 1e9f;
    for (int i = 0; i < 6; ++i) {
        for (int j = i + 1; j < 6; ++j) {
            const float d[3] = {feet[i][0] - feet[j][0], feet[i][1] - feet[j][1],
                                feet[i][2] - feet[j][2]};
            least = std::fmin(least, Length(d));
        }
    }
    Check("arrows: six apart (shafts 0.9 cm thick)", least > 0.9f);
    // A side along the axis cannot make a circle.
    Check("arrows: a side along the axis", !ArrowAt(1, 2, spot, axis, axis, 0.0f, &a));
}

void TestShape() {
    std::vector<tsv::gadgetmesh::Vertex> v;
    tsv::gadgetmesh::Range r[tsv::gadgetmesh::kShapes];
    tsv::gadgetmesh::Build(&v, r);
    const tsv::gadgetmesh::Range arrow = r[tsv::gadgetmesh::kArrowShaft];
    float lowest = 1e9f, highest = -1e9f, widest = 0.0f;
    for (uint32_t i = arrow.first; i < arrow.first + arrow.count; ++i) {
        lowest = std::fmin(lowest, v[i].p[2]);
        highest = std::fmax(highest, v[i].p[2]);
        widest = std::fmax(widest, std::hypot(v[i].p[0], v[i].p[1]));
    }
    Check("shape: an arrow from 0 to its nock", Near(lowest, 0.0f) && Near(highest, kShaftTop));
    Check("shape: its vanes reach out", widest > 1.4f && widest < 2.0f);
    Check("shape: after the occluders, so a file never replaces it",
          tsv::gadgetmesh::kArrowShaft > tsv::gadgetmesh::kFirstOccluder &&
              !tsv::gadgetmesh::IsOccluder(tsv::gadgetmesh::kArrowShaft));
    Check("shape: room for the most arrows and the rest",
          tsv::gadgetmesh::kMostShown >= 20 + kMostArrows);
}

// The grips: a right grip at the quiver with none left takes nothing.
void TestGrips() {
    using namespace tsv::bowgrips;
    Config config;
    Reaches r;
    r.known = true;
    r.quiver.object = 25.0f;
    r.quiver.spot = 10.0f;
    r.quiver.in = true;
    Check("grips: with arrows, taken", Take(r, r.quiver, false, config) == Refusal::None);
    r.quiverEmpty = true;
    Check("grips: none left, nothing", Take(r, r.quiver, false, config) == Refusal::Empty);
    Check("grips: none left is not meant elsewhere (it buzzes)", !MeantElsewhere(Refusal::Empty));
    Check("grips: its name", std::string(RefusalName(Refusal::Empty)) == "no arrows left");
    r.quiver.in = false;
    Check("grips: out of reach first", Take(r, r.quiver, false, config) == Refusal::OutOfReach);
    // The bow (left) is not the quiver.
    r.bow.object = 10.0f;
    r.bow.spot = 10.0f;
    r.bow.in = true;
    Check("grips: the bow is still taken", Take(r, r.bow, true, config) == Refusal::None);

    // The whole machine: the bow held, a press at the quiver with none left.
    Grips grips;
    tsv::vrbow::Config bow;
    Input in;
    in.reach = r;
    in.reach.quiver.in = true;
    in.tracked = false;
    in.now = 1000;
    in.grip[0] = true;
    Output out = grips.Update(bow, config, in);
    Check("machine: the bow taken", out.event == Event::TookBow && out.bow);
    in.grip[1] = true;
    in.now += 10;
    out = grips.Update(bow, config, in);
    Check("machine: none left, the grip at the quiver misses",
          out.event == Event::ArrowMissed && out.refusal == Refusal::Empty && !out.arrow);
    Check("machine: with the bow, RB still kept from the game", out.takeRight);
    // Held on, no new arrow, and no second miss.
    in.now += 10;
    out = grips.Update(bow, config, in);
    Check("machine: held, nothing more", out.event == Event::None && !out.arrow);
    // Let go; he picks some up; a new press takes one.
    in.grip[1] = false;
    in.now += 10;
    grips.Update(bow, config, in);
    in.reach.quiverEmpty = false;
    in.grip[1] = true;
    in.now += 10;
    out = grips.Update(bow, config, in);
    Check("machine: with arrows again, taken", out.event == Event::TookArrow && out.arrow);

    // Closed short of the quiver with the bow out, then arriving with none left: one miss.
    Grips late;
    Input l;
    l.reach = r;
    l.reach.quiverEmpty = true;
    l.reach.quiver.in = false;
    l.now = 5000;
    l.grip[0] = true;
    late.Update(bow, config, l);
    l.grip[1] = true;
    l.now += 10;
    out = late.Update(bow, config, l);
    Check("late: short of it", out.event == Event::ArrowMissed &&
                                    out.refusal == Refusal::OutOfReach);
    l.reach.quiver.in = true;
    l.now += 10;
    out = late.Update(bow, config, l);
    Check("late: arrived, none left, said", out.event == Event::ArrowMissed &&
                                                out.refusal == Refusal::Empty && !out.arrow);
    l.now += 10;
    out = late.Update(bow, config, l);
    Check("late: said once", out.event == Event::None);
}

}  // namespace

int main() {
    TestFile();
    TestThisBuild();
    TestMoved();
    TestCounts();
    TestMove();
    TestKeeper();
    TestArrows();
    TestShape();
    TestGrips();
    std::printf("quiver_mesh_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
