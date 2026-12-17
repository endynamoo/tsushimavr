#pragma once

// quiver_mesh.txt: Jin's own quiver where the right grip takes arrows, and its arrows showing
// how many are left. No game or Windows code here, so it is tested on its own
// (tests/quiver_mesh_selftest.cpp); CameraProbe.cpp reads and writes the game with it.
//
// The owner (2026-12-06): "wire the quiver mesh to align with where we grab in our lower back
// so we can see the arrows and arrow count".
//
// Where things are (docs/RE-NOTES.md "The quiver on Jin"):
//   - The grab: the right grip within 30 cm of the hip quiver's spot (BowGrips.h kHipQuiver, a
//     child of the belt: where the owner pressed for it in bout 121), or of the game's quiver.
//   - The game's quiver is Jin's carried thing of type 13 (the weapon type enum's `Quiver`), on
//     joint 5 (the lower spine), drawn by the game, fully lit and shadowed. A carried thing's
//     place is its local scale, rotation and position (+0x100, +0x110 a quaternion, +0x120)
//     times its joint's matrix ([[thing + 0x38] + 0x278] + (joint + 1) * 0x40): +0x93AF00 makes
//     the local matrix, +0x93B370 and GetPosition +0x93C070 multiply [static]. Its world
//     matrix is kept at +0x150 [live].
//   - In bouts 152 to 156 (269 pairs of the tanto probe's quiver and the reach log's spot) the
//     spot was a median 17 cm along the quiver's own Z from its origin (2 to 32), 6.7 cm off
//     that line (the two hang on different anchors: the spot on the belt, the quiver on joint
//     5). So the hand closes about 17 cm up the quiver from its origin: its mouth, where the
//     arrows stand out.
//
// What the mod does with it:
//   1. Since 2026-12-16 (the owner: "When riding the horse the quiver on the back clips
//      through ... attach it to the lower back instead so it can be seen"): lays the game's
//      quiver level across the lower back, its mouth behind the right hip, rigid on the hips
//      (its local place +0x120 and turn +0x110; QuiverPlace.h, back_slot.txt's quiver_* words).
//      With `quiver_lower_back 0` in back_slot.txt, the way before: moves the game's quiver
//      (only its local position, +0x120; its turn stays the game's) so that its mouth, `mouth`
//      cm along its Z from its origin, is on the grab spot. Every frame, as the spot moves with
//      the belt. A move of more than kMostMove from the game's own place is not made (something
//      is off: logged). Either way the game's own local is kept, and put back when the switch
//      goes off.
//   2. The arrows: the game's quiver mesh has no arrow count of its own (the count getter's
//      14 callers are the HUD's counters, the crafting costs, the shops and the scripts; none
//      reaches a mesh or a gear piece [static]). So the mod draws `arrows` shafts at most
//      (its own shapes, render/GadgetMeshData.h kArrowShaft: nothing of the game's), standing
//      in the quiver's mouth along its Z, as many as Jin has of the arrow kind the half bow is
//      set to (none at 0); not known: all of them.
//   3. None left: a right grip at the quiver takes no arrow, and the hand gets a short empty
//      buzz, as a gadget with none left (BowGrips.h Refusal::Empty).
//
// The arrow kind: the half bow's equipped ammo. EQUIPPED_AMMO's setter (+0x8DE400, a gear
// piece's +0x140) saves it in the inventory through +0x52C780(inventory, gear kind, ammo):
// [inventory + bank + 0x80 + gear kind * 4], the bank +0x3160 when the first save-slot test
// (+0x59A960) is true, else +0xE70 [static]. The half bow is gear kind 307 (`Mediumbow`, names
// at +0x17C07F0). The ammo is a craft item kind (0 ArrowNormal, 1 ArrowFire, 2 ArrowHeavy, 3
// ArrowPiercing, 4 ArrowExplosive, 5 ArrowSpirit: the network's EquippedArrowKind sends it as
// the same type, 0xE4) [static; the type is read from the code, not seen live]. Its count is
// the HUD's: the count getter's dword (GadgetCounts.h).
//
// quiver_mesh.txt (on with the file; the launcher writes it), one "name value" a line, #
// comments, all optional:
//   off 1        as without the file
//   move 0       leave the game's quiver where the game hangs it (the arrows still show)
//   mouth 17     cm from the game's quiver's origin up its Z to where the hand takes arrows
//   arrows 6     the most arrows drawn (0: none drawn; 1 to 12)
//   lift 0       cm the drawn arrows are raised along the quiver from the grab spot (-20 to 20)

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>

#include "game/GadgetCounts.h"

namespace tsv::quivermesh {

struct Settings {
    bool on = false;      // the file is there
    bool move = true;     // the game's quiver is moved to the grab spot
    float mouth = 17.0f;  // cm along its Z from its origin to where the hand takes arrows
    int arrows = 6;       // the most arrows drawn, 0 none
    float lift = 0.0f;    // cm along the quiver from the grab spot to the arrows' fletching
};

inline constexpr int kMostArrows = 12;
inline constexpr float kMostMove = 40.0f;  // cm from the game's own place, at most

inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.on = exists;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) {
            line.resize(hash);
        }
        std::istringstream words(line);
        std::string name;
        float value = 0.0f;
        if (!(words >> name >> value) || !std::isfinite(value)) {
            continue;
        }
        if (name == "off") {
            s.on = s.on && value == 0.0f;
        } else if (name == "move") {
            s.move = value != 0.0f;
        } else if (name == "mouth" && value >= -40.0f && value <= 60.0f) {
            s.mouth = value;
        } else if (name == "arrows" && value >= 0.0f && value <= kMostArrows) {
            s.arrows = static_cast<int>(value);
        } else if (name == "lift" && value >= -20.0f && value <= 20.0f) {
            s.lift = value;
        }
    }
    return s;
}

// ---------------------------------------------------------------------------------------
// The arrow kind and its count.

// The inventory's equipped-ammo setter on build v1053.9.1110.1020, and its bytes up to the
// write's address (the save-slot test's call, the two banks and the table's start).
inline constexpr uint32_t kEquipSet = 0x52C780;
inline constexpr char kEquipSetPattern[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 48 8B D9 "
    "4C 63 F2 48 8D 0D ?? ?? ?? ?? 41 8B E8 E8 ?? ?? ?? ?? 84 C0 74 13 48 8D 8B ?? ?? ?? ?? "
    "48 8B F1 48 8D BB ?? ?? ?? ?? EB 11 48 8D 8B ?? ?? ?? ?? 48 8B F9 48 8D B3 ?? ?? ?? ?? "
    "4E 8D 34 B5 ?? ?? ?? ?? 41 3B 2C 0E";
inline constexpr size_t kEquipSetSize = 99;
inline constexpr size_t kEquipTest = 42;      // call the save-slot test (5 bytes)
inline constexpr size_t kEquipBankTrue = 51;  // lea rcx, [rbx+disp32]: the test true
inline constexpr size_t kEquipBankElse = 61;  // lea rdi, [rbx+disp32]: the other bank
inline constexpr size_t kEquipTable = 87;     // lea r14, [r14*4+disp32]: the table's start

inline constexpr int kHalfBow = 307;  // the gear kind `Mediumbow`
inline constexpr int kGearKinds = 336;
inline constexpr int kArrowKinds = 6;  // craft items 0 to 5

inline const char* ArrowKindName(int kind) {
    static const char* const kNames[kArrowKinds] = {"normal",   "fire",      "heavy",
                                                    "piercing", "explosive", "spirit"};
    return kind >= 0 && kind < kArrowKinds ? kNames[kind] : "not known";
}

struct EquipPath {
    bool found = false;
    uint32_t setter = 0;
    uint32_t slotByte = 0;   // the byte its save-slot test reads
    uint8_t slotValue = 0;   // the value that makes the test true
    int32_t bankTrue = 0;    // the bank then, from the inventory
    int32_t bankElse = 0;    // the bank otherwise
    int32_t table = 0;       // the equipped ammo of gear kind g at bank + table + g*4
    uint32_t inventory = 0;  // the inventory (the count path's, without its +0x28)
};

// Follows the setter at `at`; its save-slot test must read the byte the count path's does.
// `fetch(rva, size)` as GadgetCounts.h's Follow.
template <typename Fetch>
bool FollowEquip(uint32_t at, Fetch&& fetch, const gadgetcounts::Path& counts, EquipPath& out) {
    namespace gc = gadgetcounts;
    out = EquipPath{};
    if (!counts.found || counts.inventoryArg < 0x28) {
        return false;
    }
    const uint8_t* set = fetch(at, kEquipSetSize);
    if (!gc::Matches(set, kEquipSetPattern, kEquipSetSize)) {
        return false;
    }
    EquipPath path;
    path.setter = at;
    const uint32_t test = gc::Target(at + kEquipTest, set + kEquipTest, 1, 5);
    const uint8_t* t = fetch(test, gc::kSlotTestSize);
    if (!gc::Matches(t, gc::kSlotTestPattern, gc::kSlotTestSize)) {
        return false;
    }
    path.slotByte = gc::Target(test, t, 2, 7);
    path.slotValue = t[6];
    path.bankTrue = gc::Int32At(set + kEquipBankTrue + 3);
    path.bankElse = gc::Int32At(set + kEquipBankElse + 3);
    path.table = gc::Int32At(set + kEquipTable + 4);
    path.inventory = counts.inventoryArg - 0x28;
    // Its other two leas are the same two banks the other way round.
    if (gc::Int32At(set + 70 + 3) != path.bankElse || gc::Int32At(set + 80 + 3) != path.bankTrue) {
        return false;
    }
    if (path.slotByte != counts.slotByte || !gc::SaneBank(path.bankTrue) ||
        !gc::SaneBank(path.bankElse) || path.bankTrue == path.bankElse || path.table < 0 ||
        path.table > 0x1000) {
        return false;
    }
    path.found = true;
    out = path;
    return true;
}

// Where the equipped ammo of gear kind `gear` is (from the image's base), for the save-slot
// byte `slot`; 0 when not found.
inline uint32_t EquippedAt(const EquipPath& path, uint8_t slot, int gear) {
    if (!path.found || gear < 0 || gear >= kGearKinds) {
        return 0;
    }
    return path.inventory + static_cast<uint32_t>(slot == path.slotValue ? path.bankTrue
                                                                          : path.bankElse) +
           static_cast<uint32_t>(path.table) + static_cast<uint32_t>(gear) * 4u;
}

// An arrow kind read from the game: -1 (not known) unless it is one of the six.
inline int ArrowKind(bool read, int32_t value) {
    return read && value >= 0 && value < kArrowKinds ? value : -1;
}

// How many arrows are drawn for `count` (-1 not known: all of them).
inline int Shown(int count, int most) {
    if (most <= 0) {
        return 0;
    }
    return count < 0 ? most : (count < most ? count : most);
}

// None left: the quiver gives nothing. Not known is not empty.
inline bool Empty(bool on, int count) { return on && count == 0; }

// ---------------------------------------------------------------------------------------
// Moving the game's quiver.

inline float Length(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// Where the quiver's origin goes for its mouth to be on `spot`: `mouth` cm back down its
// `axis` (any length). False for an axis of no length.
inline bool Origin(const float spot[3], const float axis[3], float mouth, float out[3]) {
    const float len = Length(axis);
    if (!(len > 1.0e-4f) || !std::isfinite(len)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = spot[k] - mouth * axis[k] / len;
    }
    return true;
}

// The local position that puts a thing on `joint` (rows X, Y, Z and the place, as the game's
// joint matrices) at `wanted`: p = l.x * X + l.y * Y + l.z * Z + place, as GetPosition does.
// False when the joint's axes cannot be inverted.
inline bool LocalFor(const float joint[16], const float wanted[3], float out[3]) {
    const float* a = joint;      // X
    const float* b = joint + 4;  // Y
    const float* c = joint + 8;  // Z
    const float d[3] = {wanted[0] - joint[12], wanted[1] - joint[13], wanted[2] - joint[14]};
    // Solve l.x a + l.y b + l.z c = d by Cramer's rule.
    const auto det3 = [](const float* u, const float* v, const float* w) {
        return u[0] * (v[1] * w[2] - v[2] * w[1]) - u[1] * (v[0] * w[2] - v[2] * w[0]) +
               u[2] * (v[0] * w[1] - v[1] * w[0]);
    };
    const float det = det3(a, b, c);
    if (!(std::fabs(det) > 1.0e-6f) || !std::isfinite(det)) {
        return false;
    }
    out[0] = det3(d, b, c) / det;
    out[1] = det3(a, d, c) / det;
    out[2] = det3(a, b, d) / det;
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

// The game's own local position of the quiver (and, since 2026-12-16, its local turn, +0x110,
// for the lower back: QuiverPlace.h), kept so that it can be put back: taken the first time a
// thing is seen, and again whenever what is read is not what the mod wrote last (the game set it
// again: a load, a change of gear).
class Keeper {
public:
    // `read`: its local position now; `turn` its local turn now (x y z w), or null when the turn
    // is not kept. Returns true when the game's own was (re)taken and differs from before. The
    // place and the turn are each the game's own unless they are what the mod wrote last, so a
    // game that set only one of them again (its turn each image, say) keeps the other's own.
    bool Seen(uintptr_t item, const float read[3], const float turn[4] = nullptr) {
        if (item != item_) {
            item_ = item;
            wrote_ = false;
            wroteTurn_ = false;
            std::memcpy(own_, read, sizeof(own_));
            turnKnown_ = turn != nullptr;
            if (turn) std::memcpy(ownTurn_, turn, sizeof(ownTurn_));
            return true;
        }
        bool changed = false;
        if (!(wrote_ && Same(read, written_))) {
            // Not moved yet, or the game set it again.
            changed = !Same(read, own_);
            std::memcpy(own_, read, sizeof(own_));
            wrote_ = false;
        }
        if (turn && !(wroteTurn_ && SameTurn(turn, writtenTurn_))) {
            changed = changed || (turnKnown_ && !SameTurn(turn, ownTurn_));
            std::memcpy(ownTurn_, turn, sizeof(ownTurn_));
            turnKnown_ = true;
            wroteTurn_ = false;
        }
        return changed;
    }
    void Wrote(const float local[3], const float turn[4] = nullptr) {
        std::memcpy(written_, local, sizeof(written_));
        wrote_ = true;
        wroteTurn_ = turn != nullptr;
        if (turn) std::memcpy(writtenTurn_, turn, sizeof(writtenTurn_));
    }
    // Whether `item`'s place (and turn, when the mod wrote one) read now is still what the mod wrote
    // last: the game has not set its own since (the bow taken into the hand: BowPlace.h).
    bool Ours(uintptr_t item, const float read[3], const float turn[4]) const {
        return item && item == item_ && wrote_ && Same(read, written_) &&
               (!wroteTurn_ || (turn && SameTurn(turn, writtenTurn_)));
    }
    // After putting the game's own back (or losing the thing).
    void Forget() {
        item_ = 0;
        wrote_ = false;
        wroteTurn_ = false;
    }
    uintptr_t item() const { return item_; }
    bool wrote() const { return wrote_; }
    bool wroteTurn() const { return wrote_ && wroteTurn_; }
    const float* own() const { return own_; }
    bool turnKnown() const { return turnKnown_; }
    const float* ownTurn() const { return ownTurn_; }

    // Two turns the same (q and -q are one turn; either of any length).
    static bool SameTurn(const float a[4], const float b[4]) {
        const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
        const float la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2] + a[3] * a[3]);
        const float lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2] + b[3] * b[3]);
        if (!(la > 1.0e-3f) || !(lb > 1.0e-3f)) return false;
        return std::fabs(std::fabs(d) / (la * lb) - 1.0f) <= 1.0e-4f;
    }

private:
    static bool Same(const float a[3], const float b[3]) {
        return std::fabs(a[0] - b[0]) <= 0.01f && std::fabs(a[1] - b[1]) <= 0.01f &&
               std::fabs(a[2] - b[2]) <= 0.01f;
    }
    uintptr_t item_ = 0;
    bool wrote_ = false;
    bool wroteTurn_ = false;
    bool turnKnown_ = false;
    float own_[3] = {};
    float written_[3] = {};
    float ownTurn_[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float writtenTurn_[4] = {0.0f, 0.0f, 0.0f, 1.0f};
};

// Whether a move from the game's own local to `next` is small enough to make.
inline bool MoveOk(const float own[3], const float next[3]) {
    const float d[3] = {next[0] - own[0], next[1] - own[1], next[2] - own[2]};
    const float len = Length(d);
    return std::isfinite(len) && len <= kMostMove;
}

// ---------------------------------------------------------------------------------------
// The drawn arrows.

// An arrow's shape (render/GadgetMeshData.h kArrowShaft): Z 0 deep in the quiver, the
// fletching from kFletchFrom to kFletchTo, the nock to kShaftTop. The hand closes on the
// fletching's foot, so that is put on the grab spot.
inline constexpr float kFletchFrom = 16.0f;
inline constexpr float kFletchTo = 24.0f;
inline constexpr float kShaftTop = 25.0f;
inline constexpr float kSpread = 1.7f;   // cm from the quiver's line to each arrow
inline constexpr float kSplay = 0.07f;   // each leans out this much per cm up (about 4 deg)

struct Arrow {
    float at[3];  // its Z 0
    float z[3];   // unit, up the arrow
    float x[3];   // unit, square to it
};

// Arrow `i` of `n` (0 <= i < n) in the quiver's mouth: its fletching's foot `lift` cm up the
// quiver's `axis` from `spot`, round the line in a little circle, each leaning out a little.
// `side` is any direction not along the axis.
inline bool ArrowAt(int i, int n, const float spot[3], const float axis[3], const float side[3],
                    float lift, Arrow* out) {
    const float len = Length(axis);
    if (n <= 0 || i < 0 || i >= n || !(len > 1.0e-4f)) {
        return false;
    }
    const float up[3] = {axis[0] / len, axis[1] / len, axis[2] / len};
    // u, v: square to the axis and to each other.
    const float along = side[0] * up[0] + side[1] * up[1] + side[2] * up[2];
    float u[3] = {side[0] - along * up[0], side[1] - along * up[1], side[2] - along * up[2]};
    const float ul = Length(u);
    if (!(ul > 1.0e-4f)) {
        return false;
    }
    for (float& c : u) {
        c /= ul;
    }
    const float v[3] = {up[1] * u[2] - up[2] * u[1], up[2] * u[0] - up[0] * u[2],
                        up[0] * u[1] - up[1] * u[0]};
    // One in the middle; the others round it, a golden angle apart.
    const float r = n == 1 ? 0.0f : kSpread * (i == 0 ? 0.35f : 1.0f);
    const float angle = 2.39996f * static_cast<float>(i);
    const float dir[3] = {std::cos(angle) * u[0] + std::sin(angle) * v[0],
                          std::cos(angle) * u[1] + std::sin(angle) * v[1],
                          std::cos(angle) * u[2] + std::sin(angle) * v[2]};
    const float lean = r > 0.0f ? kSplay : 0.0f;
    float z[3] = {up[0] + lean * dir[0], up[1] + lean * dir[1], up[2] + lean * dir[2]};
    const float zl = Length(z);
    for (float& c : z) {
        c /= zl;
    }
    // The fletching's foot at the spot (plus lift and its place round the line).
    for (int k = 0; k < 3; ++k) {
        const float foot = spot[k] + lift * up[k] + r * dir[k];
        out->at[k] = foot - kFletchFrom * z[k];
        out->z[k] = z[k];
    }
    // x: square to z, near u.
    const float uz = u[0] * z[0] + u[1] * z[1] + u[2] * z[2];
    float x[3] = {u[0] - uz * z[0], u[1] - uz * z[1], u[2] - uz * z[2]};
    const float xl = Length(x);
    for (int k = 0; k < 3; ++k) {
        out->x[k] = x[k] / xl;
    }
    return true;
}

}  // namespace tsv::quivermesh
