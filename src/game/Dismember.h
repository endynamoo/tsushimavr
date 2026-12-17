#pragma once

// Dismemberment (dismember.txt, 2026-12-06): a killing real hit cuts the head or a limb off with
// the game's own dismemberment, which the game has but never calls itself. No game or Windows
// code here, so it is tested on its own (tests/dismember_selftest.cpp); DismemberGame.cpp reads
// the enemy and calls the game with it. docs/DISMEMBER.md has the whole story, and
// build/housekeeping/captures/DISMEMBERMENT-RESEARCH-2026-12-06.md the research.
//
// [static, build v1053.9.1110.1020, disassembled 2026-12-06]
//   SETUP_DISMEMBERMENT +0x6A1010(person, slot 0..2, u64 row key): the row of that key in his
//     definition's rows ([[person+0x28]+0x398], 16 bytes {key, data}, count +0x3A0) goes in his
//     slot (person+0x4028 + slot*8); with no such row the slot stays 0.
//   DISMEMBER +0x68F3D0(person, slot, u64 joint or -1): hides the row's groups on him (the u16
//     group indices at fragment def +0x330, count +0x338: mesh, physics, attachments), shows the
//     stump groups (+0x340), makes the cut piece (+0x5A3B10, then +0x9D4D00 gives it), and with
//     -1 lets it go (+0x849830 moves it off his children to the world), makes it dynamic,
//     gives it 50 cm/s along its own motion (vtable +0x178) and a little spin (+0x180), and
//     despawns it 10 to 20 s later (+0x5C8). No blood. The piece is not his child after that,
//     so DROP's walk over person+0x2C8 cannot find it: a mid hook just after +0x9D4D00 hands it
//     over (kPieceMade), only while the mod's own call runs.
//   The piece's vtable +0x178 (CDismemberFragment +0x591F50) calls +0x93F840, which stores the
//     linear velocity at +0x1E0 (zero when tiny; nothing while it is still attached). DROP
//     +0x68FC80 pairs it with +0x93FE50, the getter: it is the velocity, in the world's cm/s.
//   SET_BLOOD_LEVEL's native is `movss xmm2, [rdx]; mov edx, 1; jmp +0x591870`: the body's
//     blood (the render model's level, +0x9DABF0). ADD_BLOOD_AT_POS_JOINT +0x587250(actor,
//     float, u64 joint hash, float3* pos, float, float3* dir, float, float, float 1, bool 1,
//     float -1/255): the meaning of its floats is NOT known, so `spot` is off by default.
//   The player's Blood option: the prefs writer saves the byte +0x1CF535B under the name
//     "show_blood" (+0x5548E1, the lea after it names the string); 0 is off.
//   The group table +0x58A1A0(person) -> {ptr, count}, 0x40-byte records, then a sorted
//     {u64 hash, record*} index (+0x58D4E0). A record's u16 range [+4, +6) is the physics
//     entries it hides: person+0x300's array [+0x18], 0x28 bytes each, count [+0x20] (+0x9E32D0,
//     and +0x9E3510 takes an entry's index as (entry - array) / 0x28). The blade's ray gives
//     such an entry (RealHit: [part+0x10] is person+0x300), so a row whose groups hold the
//     struck entry is the part the blade met: the learned row.
//   The skeleton: [def+0x190] -> [+0x18] = the rig: joint count +0x18 (int), joint hashes +0x20
//     (u64 each; +0x9E5640). His world joints: [person+0x278] + (joint + 1) * 0x40, place +0x30.
//
// What is not known yet (the probe's logs tell): which row is which part, class by class (bout
// 217's basic swordsman: rows 218BEF2E38174589 and 3D1DB7463D0B575C); whether enemies share
// Jin's 655-joint rig (BONE-MAP.md: the probe compares the joint hashes); whether the struck
// entry lies in a row's physics ranges. None of the calls has been run in the game yet.
//
// 2026-12-10 (the owner: "The head doesn't come off, but the arms come off with the finisher";
// docs/DISMEMBER.md "The head, 2026-12-10"): the two rows every basic class has are the LEFT and
// RIGHT ARM, not a head. Their first groups' hashes differ by exactly 6 * 101^4, which is the
// game's name hash (h = h * 101 + c) with 'l' against 'r' five letters from the end; the game
// arms them in his slots 0 and 1 at his spawn and its own finisher cuts them (the arms the owner
// saw). dismember.txt's `row 218BEF2E38174589 head` named the left arm the head, so a neck cut
// could only have taken an arm. Every group's physics range is 0-0 (no collider is in a row) and
// the struck entry 4 of 17/18 is the chest (struck from 88 to 177 cm), so the neck is now told by
// his own joints, found by name: "c_head" (0xF49650839C) and "c_neck*". The head comes off only
// where his definition has a head row (only the Halberdman had a third row, 0F7FD04893972489,
// piece kind 14, seen so far): an unnamed row is taken on a neck cut as a guess and logged.
//
// 2026-12-10, research/head-fragment (docs/DISMEMBER.md "The head's groups"): groups are named
// after his meshes (GameHash("<mesh>_grp")), so the head's groups of every enemy kind are known
// (HeadGroups.h), and the Halberdman's row is his head ("mongols_06_head_grp" and his helmet). A
// row's flung piece is a model of its own (the arm row's shows piece groups 0-3), so an arm row
// re-pointed at the head would fling an arm: `head_row own` (the default) hides his head groups
// and shows his neck stump with the game's own group workers, where he has no head row.

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/SigScan.h"
#include "game/Decap.h"
#include "game/HeadGroups.h"

namespace tsv::dismember {

inline constexpr char kName[] = "dismember";

// --- The game's code, at its place on build v1053.9.1110.1020, and its signature -------------

struct Piece {
    const char* name;
    uint32_t rva;
    const char* pattern;
    bool unique;  // the pattern matches once in .text: it can be searched for on another build
};

inline constexpr Piece kSetup = {
    "SETUP_DISMEMBERMENT", 0x6A1010,
    "83 FA 02 77 ?? 48 63 C2 4C 8D 0C C1 49 C7 81 28 40 00 00 00 00 00 00 48 8B 49 28 48 8B 81 "
    "98 03",
    true};
inline constexpr Piece kDismember = {
    "DISMEMBER", 0x68F3D0,
    "4C 8B DC 41 57 48 81 EC 00 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 70 01 00 00 "
    "48 63 C2 4C 8B F9 4C 89 84 24 20 01 00 00 48 8B 84 C1",
    true};
// In DISMEMBER: `call +0x9D4D00; mov r14, rax; test esi, esi; jle`. The hook goes on the mov,
// where rax is the piece.
inline constexpr uint32_t kPieceCallFrom = 0x319;  // from DISMEMBER's start
inline constexpr uint32_t kPieceHookFrom = 0x31E;
inline constexpr char kPieceMadePattern[] = "E8 ?? ?? ?? ?? 4C 8B F0 85 F6 7E ??";
// DISMEMBER's own calls to the group workers (2026-12-10, disassembled): `call +0x589160` (is the
// group removed: the bit of its index in [person+0x4F0]) at +0x130, `call +0x58EFF0` (the
// group-remove worker: hides its mesh, physics and children and sets its removed bits [+0xC,
// +0xE) in person+0x4E8) at +0x172 and `call +0x5875A0` (the group-add worker: shows it) at +0x26D,
// each taking (person, his group record). The mod's own head calls the two workers the same way.
inline constexpr uint32_t kRemovedCheckFrom = 0x130;
inline constexpr uint32_t kRemoveCallFrom = 0x172;
inline constexpr uint32_t kAddCallFrom = 0x26D;
inline constexpr uint32_t kRemoveGroup = 0x58EFF0;
inline constexpr uint32_t kAddGroup = 0x5875A0;
inline constexpr uint32_t kIsRemoved = 0x589160;
// Both workers start alike: `mov [rsp+10h], rbx; mov [rsp+18h], rbp; push rdi; sub rsp, 20h;
// movzx eax, word [rdx]; mov rbp, rcx; movzx ecx, word [rdx+2]; mov rdi, rdx; cmp ax, cx; jae`.
inline constexpr char kGroupWorkerPattern[] =
    "48 89 5C 24 10 48 89 6C 24 18 57 48 83 EC 20 0F B7 02 48 8B E9 0F B7 4A 02 48 8B FA 66 3B "
    "C1 73";
inline constexpr char kIsRemovedPattern[] =
    "8B C2 44 8B CA 99 41 83 E1 3F 83 E2 3F 03 C2 C1 F8 06 4C 63 C0 48 8B 81 F0 04 00 00";
inline constexpr uint32_t kRemovedAt = 0x4F0;  // the removed groups' bits: u64 words
// DROP_DISMEMBER_FRAGMENT's worker (person, slot), verified 2026-12-14 (disassembly): for each of
// his children (person+0x2C8, next +0x40) that is a CDismemberFragment of that slot's data, it reads
// the piece's velocities (+0x93FE50, +0x9402B0), detaches it (+0x849830(piece, 0, 0x13)), makes it
// dynamic (+0x9E4770(piece+0x300, 2)), gives the velocities back through vtable +0x178 and +0x180
// and sets its despawn time, as DISMEMBER's -1 path does.
inline constexpr Piece kDrop = {
    "DROP_DISMEMBER_FRAGMENT's worker", 0x68FC80,
    "4C 8B DC 53 41 56 48 81 EC 08 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 70 48 63 C2 "
    "48 8B D9 4C 8B B4 C1 28 40 00 00",
    true};
inline constexpr uintptr_t kChildrenAt = 0x2C8;  // his first child; each child's next at +0x40
inline constexpr uintptr_t kChildNext = 0x40;
// In DISMEMBER's frame at the piece's hook (+0x31E): its saved joint argument (r8, -1 or a joint's
// hash) at rsp+0x120 and the slot's data at rsp+0x110; the person in r15.
inline constexpr uintptr_t kHookJointAt = 0x120;
inline constexpr uintptr_t kHookDataAt = 0x110;
inline constexpr Piece kBloodLevel = {
    "SET_BLOOD_LEVEL's worker", 0x591870,
    "48 89 5C 24 18 56 48 83 EC 30 48 8B D9 0F 29 74 24 20 48 8B 89 E8 02 00 00 0F 28 F2 8B F2 "
    "E8 ??",
    true};
inline constexpr Piece kBloodAt = {
    "ADD_BLOOD_AT_POS_JOINT's worker", 0x587250,
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 70 48 8B D9 0F 29 74 24 60 48 8B 89 80 05 00 00 "
    "49 8B",
    true};
inline constexpr Piece kGroups = {
    "the group table", 0x58A1A0,
    "48 83 EC 28 48 8B 81 80 05 00 00 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? 48 05 90 00 00 00 "
    "48 83",
    true};
// The prefs writer: movzx r8d, byte [rip+X] (the option); lea rdx, [rip+Y] (its name).
inline constexpr Piece kBloodOption = {"the Blood option's writer", 0x5548E1,
                                       "44 0F B6 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ??", false};
inline constexpr uint32_t kBloodOptionByte = 0x1CF535B;
inline constexpr char kBloodOptionName[] = "show_blood";
// The piece's class (vtable +0x20) and its velocity setter (vtable +0x178), checked on each
// piece through its own vtable.
inline constexpr char kPieceKindGetter[] = "B8 24 00 00 00 C3";  // CDismemberFragment, 36
inline constexpr char kPieceVelocityPattern[] =
    "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 8B 8B 28 03 00 00 48 85 C9 74 ?? 48 39 59 40 "
    "75 ??";
inline constexpr uint32_t kPieceVelocityCall = 9;  // the E8 to +0x93F840
inline constexpr char kSetVelocityPattern[] =
    "48 83 79 38 00 74 ?? 0F 10 0A 0F 57 C0 0F C2 C8 00 0F 50 C1 83 E0 07 3C 07 0F 85 ?? ?? ?? "
    "?? 0F";
inline constexpr uint32_t kSetVelocity = 0x93F840;
inline constexpr uint32_t kPieceVtable = 0x1172778;  // for the log and the selftest
// The natives' thunks (selftest only: the pairing with the targets above).
inline constexpr uint32_t kDismemberThunk = 0xCFDF30;  // jmp at +0x13 and +0x1E
inline constexpr uint32_t kSetupThunk = 0xCFE760;      // jmp at +6
inline constexpr uint32_t kBloodLevelThunk = 0xCFD210; // jmp at +9
inline constexpr uint32_t kBloodAtThunk = 0xCEF2B0;    // call at +0x86

// --- His fields ------------------------------------------------------------------------------
inline constexpr uint32_t kDefAt = 0x28;
inline constexpr uint32_t kRowsAt = 0x398;  // in the definition
inline constexpr uint32_t kRowCountAt = 0x3A0;
inline constexpr uint32_t kSlotsAt = 0x4028;  // 3 slots
inline constexpr int kSlots = 3;
inline constexpr uint32_t kRowDefsAt = 0x20;    // in a row's data: its fragment defs
inline constexpr uint32_t kRowDefCountAt = 0x28;
inline constexpr int32_t kFragmentClass = 0x2EA;  // [fragment def + 0x10]
inline constexpr uint32_t kHideAt = 0x330;   // u16 group indices, count +0x338
inline constexpr uint32_t kStumpAt = 0x340;  // count +0x348
inline constexpr uint32_t kShowAt = 0x350;   // on the piece, parallel to +0x330
inline constexpr uint32_t kPieceKindAt = 0x50;
inline constexpr int kMostGroups = 64;  // DISMEMBER's own limit
inline constexpr uint32_t kGroupSize = 0x40;
inline constexpr uint32_t kPhysicsAt = 0x300;  // person+0x300: [+0x18] entries, [+0x20] count
inline constexpr uint32_t kPhysicsEntry = 0x28;
inline constexpr uint32_t kBloodyAt = 0x10B;   // IS_BLOODY: [def+0x10B]
inline constexpr uint32_t kStagesAt = 0x2D8;   // the scenery stage table (approach c): logged
inline constexpr uint32_t kModelAt = 0x18;     // [def+0x18], given to the piece's spawn
inline constexpr uint32_t kSkeletonAt = 0x190;
inline constexpr uint32_t kJointsAt = 0x278;
inline constexpr uint32_t kPieceVelocityAt = 0x1E0;
inline constexpr uint32_t kPieceDespawnAt = 0x5C8;
inline constexpr int kMostRows = 16;
inline constexpr int kMostJoints = 2048;

// --- The parts ---------------------------------------------------------------------------------
enum class Part : uint8_t { None, Head, Arm, Leg, Body };
enum class Side : uint8_t { Any, Left, Right };

inline const char* PartName(Part p) {
    switch (p) {
        case Part::Head: return "head";
        case Part::Arm: return "arm";
        case Part::Leg: return "leg";
        case Part::Body: return "body";
        default: return "none";
    }
}
inline const char* SideName(Side s) {
    return s == Side::Left ? "left " : s == Side::Right ? "right " : "";
}

// The cuttable bones on Jin's 655-joint rig (docs/BONE-MAP.md), used when the probe finds that
// the enemy has the same joint hashes there. `radius`: how far from the bone the blade's meeting
// point may be, cm.
struct Bone {
    Part part;
    Side side;
    const char* name;
    int from, to;
    float radius;
};
inline constexpr Bone kBones[] = {
    {Part::Head, Side::Any, "neck", 12, 17, 10.0f},
    {Part::Arm, Side::Left, "upper arm", 499, 505, 8.0f},
    {Part::Arm, Side::Left, "forearm", 505, 513, 7.0f},
    {Part::Arm, Side::Right, "upper arm", 546, 553, 8.0f},
    {Part::Arm, Side::Right, "forearm", 553, 561, 7.0f},
    {Part::Leg, Side::Left, "thigh", 595, 596, 11.0f},
    {Part::Leg, Side::Left, "shin", 596, 597, 9.0f},
    {Part::Leg, Side::Right, "thigh", 616, 617, 11.0f},
    {Part::Leg, Side::Right, "shin", 617, 618, 9.0f},
};
inline constexpr int kBoneCount = static_cast<int>(sizeof(kBones) / sizeof(kBones[0]));
inline constexpr int kJinJoints = 655;
// The joints whose hashes must equal Jin's for the bones above to be used on him.
inline constexpr int kRigCheck[] = {12, 17, 499, 505, 513, 546, 553, 561, 595, 597, 616, 618};
inline constexpr int kRigChecks = static_cast<int>(sizeof(kRigCheck) / sizeof(kRigCheck[0]));

// The part by height above his feet, without bones (DamagePower.h's lines): the head and neck
// from 145 cm, the legs below 85 cm; between them the body (an arm cannot be told from it).
inline constexpr float kNeckAbove = 138.0f;  // 2026-12-11 (was 145)
inline constexpr float kLegsBelow = 85.0f;
inline Part PartAtHeight(float height) {
    if (!std::isfinite(height)) return Part::None;
    return height >= kNeckAbove ? Part::Head : height < kLegsBelow ? Part::Leg : Part::Body;
}

// --- dismember.txt -------------------------------------------------------------------------------
enum class HeadRowMode : uint8_t { Own, Game, Off };
inline const char* HeadRowModeName(HeadRowMode m) {
    return m == HeadRowMode::Own ? "own" : m == HeadRowMode::Game ? "game" : "off";
}
// Words on any line: "off" (nothing), "probe" (the logs only, no cut), "on" (both; the default,
// also with no file), "quiet" (no probe lines), "power 1" (the least DamagePower power for a
// cut), "across 45" (the least angle between the limb and the blade's swept plane, degrees),
// "push 0.3" (of the blade's speed to the piece), "push_most 900" (cm/s), "lift 150" (cm/s up),
// "blood 1" (the body's blood level after a cut; 0 none), "spot" (also blood at the cut, whose
// arguments are not known), "ignore_blood_option" (cut although the player turned Blood off),
// "max 6" (pieces at once), "parts head arms legs" (which may be cut), "row <hex> <part>"
// (that row is that part: head, arm, arm_l, arm_r, leg, leg_l, leg_r), and for the neck alone
// "head_across 30" (deg), "head_power 0.8" (default: `power`) and "head_gap 750" (ms); the
// flying head and the neck's blood have Decap.h's words.
inline constexpr int kMostTable = 16;

struct RowEntry {
    uint64_t key = 0;
    Part part = Part::None;
    Side side = Side::Any;
    bool verified = false;  // kKnownRows: proven from the game's data; dismember.txt cannot rename it
};

struct Config {
    bool probe = true;
    bool cut = true;
    float power = 1.0f;       // 0 to 3
    float across = 45.0f;     // 0 to 90
    float push = 0.3f;        // 0 to 2
    float pushMost = 900.0f;  // 0 to 5000
    float lift = 150.0f;      // 0 to 1000
    float blood = 1.0f;       // 0 to 1
    bool spot = false;
    bool ignoreBloodOption = false;
    int most = 6;  // 1 to 20
    bool head = true, arms = true, legs = true;
    RowEntry rows[kMostTable];
    int rowCount = 0;
    // `head_row <i>`: with no row named head, a neck cut takes his row i (an A/B: bout 227's
    // enemies all had the two rows 218BEF2E38174589 and 3D1DB7463D0B575C). -1: none.
    int headRow = -1;
    // `head_row own|game|off` (2026-12-10, docs/DISMEMBER.md "The head's groups"): own (the
    // default) takes the game's head row where his definition has one (a row hiding a head
    // group by name: the Halberdman's), else the mod's own head (his head groups hidden and his
    // neck stump shown by the game's own group workers, as DISMEMBER does; no flying piece).
    // game: only his own rows, guesses included (before 2026-12-10). off: no head cut.
    HeadRowMode headMode = HeadRowMode::Own;
    // `groups`: log every group of each enemy kind once, on its first hit (read only).
    bool groups = false;
    // `skip_brutes on|off`: no head cut on a brute (his archetype's name has "Brute": Brute,
    // OniBrute, OniBruteElite, BloodBrute; the owner: "the brute's kind of too tall").
    bool skipBrutes = true;
    // `finisher keep|replace`: keep (the default, 2026-12-10) leaves the game's finisher where it
    // plays and a qualifying neck cut takes the head off when he dies in it; replace is bout 227's
    // way (a qualifying cut kills by the player's own hit and there is no finisher).
    bool keepFinisher = true;
    // Decapitation stage 1 (docs/DECAPITATION.md "The trigger", 2026-12-11): a neck cut has its
    // own tests. `head_across 30`: the least angle across the neck (a diagonal neck slice is the
    // natural VR swing; the Halberdman's refusal was 38 deg). `head_power <x>`: the least power
    // for a neck kill (-1, the default: the limbs' `power`). `head_gap 750`: at most one head off
    // per this many ms (the rate limit; `max` still caps the game's pieces).
    float headAcross = 30.0f;  // 0 to 90
    float headPower = -1.0f;   // 0 to 3, or -1: `power`
    int headGapMs = 750;       // 0 to 10000
    // Decapitation stages 2 and 3 (Decap.h): the flying head and the neck's blood, by the words
    // `head_fly`, `fly_most`, `head_push`, `head_push_most`, `head_lift`, `head_spin`,
    // `head_seam`, `head_bleed` and `bleed_ms`.
    decap::Settings fly;
    // dismember (2026-12-14): the game's own pieces (its finishers' arm cuts). `game_pieces
    // drop|keep`: drop (the default) lets a piece the game left hanging on his joint go (the game's
    // own DROP_DISMEMBER_FRAGMENT) once the ragdoll takes his body, or `piece_drop_ms` after his
    // death; keep leaves them as the game has them. `piece_away <cm/s>`: every game piece is also
    // pushed that fast away from his body across the ground (and `lift` up), so it does not fall
    // into the corpse (0: the game's own 50 cm/s only).
    bool dropPieces = true;
    int pieceDropMs = 1500;    // 0 to 10000
    float pieceAway = 200.0f;  // 0 to 1000
    // mushin-dismember (2026-12-14, the owner: "Mushin should dismember every time"): `mushin
    // always` (the default) makes every kill in Mushin's focus take a part off: the neck or above
    // the shoulders the head, near an arm that arm (the game's own row), anywhere else the head;
    // no power, angle or thrust test, and brutes, bosses, `head_gap` and `max` do not refuse it
    // (only what the game cannot do: no head groups, no rows). `mushin rules` (or `mushin_always
    // off`) gives Mushin's kills the ordinary rules (its strike still needs no power or angle).
    bool mushinAlways = true;
    bool said = false;  // a word was given (for the log)
};

inline bool operator==(const Config& a, const Config& b) {
    if (a.rowCount != b.rowCount) return false;
    for (int i = 0; i < a.rowCount; ++i) {
        if (a.rows[i].key != b.rows[i].key || a.rows[i].part != b.rows[i].part ||
            a.rows[i].side != b.rows[i].side) {
            return false;
        }
    }
    return a.probe == b.probe && a.cut == b.cut && a.power == b.power && a.across == b.across &&
           a.push == b.push && a.pushMost == b.pushMost && a.lift == b.lift &&
           a.blood == b.blood && a.spot == b.spot && a.ignoreBloodOption == b.ignoreBloodOption &&
           a.most == b.most && a.head == b.head && a.arms == b.arms && a.legs == b.legs &&
           a.headRow == b.headRow && a.skipBrutes == b.skipBrutes &&
           a.keepFinisher == b.keepFinisher && a.headMode == b.headMode && a.groups == b.groups &&
           a.headAcross == b.headAcross && a.headPower == b.headPower &&
           a.headGapMs == b.headGapMs && a.fly == b.fly && a.dropPieces == b.dropPieces &&
           a.pieceDropMs == b.pieceDropMs && a.pieceAway == b.pieceAway &&
           a.mushinAlways == b.mushinAlways;
}

inline bool ParsePart(const std::string& w, Part* part, Side* side) {
    *side = Side::Any;
    if (w == "head" || w == "neck") *part = Part::Head;
    else if (w == "arm") *part = Part::Arm;
    else if (w == "arm_l" || w == "arml" || w == "left_arm") { *part = Part::Arm; *side = Side::Left; }
    else if (w == "arm_r" || w == "armr" || w == "right_arm") { *part = Part::Arm; *side = Side::Right; }
    else if (w == "leg") *part = Part::Leg;
    else if (w == "leg_l" || w == "legl" || w == "left_leg") { *part = Part::Leg; *side = Side::Left; }
    else if (w == "leg_r" || w == "legr" || w == "right_leg") { *part = Part::Leg; *side = Side::Right; }
    else return false;
    return true;
}

inline bool ParseKey(const std::string& w, uint64_t* key) {
    std::string s = w;
    if (s.size() > 2 && s[0] == '0' && s[1] == 'x') s = s.substr(2);
    if (s.empty() || s.size() > 16) return false;
    for (char c : s) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    }
    *key = std::strtoull(s.c_str(), nullptr, 16);
    return *key != 0;
}

inline Config Parse(const std::string& text) {
    Config c;
    std::string words[96];
    int count = 0;
    std::string word;
    // A '#' starts a comment to the end of its line (2026-12-11: a comment's "off" turned every
    // cut off for a headset session).
    bool comment = false;
    for (size_t i = 0; i <= text.size() && count < 96; ++i) {
        char ch = i < text.size() ? text[i] : ' ';
        if (ch == '#') comment = true;
        if (ch == '\n' || ch == '\r') comment = false;
        if (comment) ch = ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) return;
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) *out = v;
    };
    bool partsGiven = false;
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (decap::ParseWord(words, count, &i, &c.fly)) continue;
        if (w == "off") {
            c.probe = false;
            c.cut = false;
        } else if (w == "probe") {
            c.probe = true;
            c.cut = false;
        } else if (w == "on") {
            c.cut = true;
        } else if (w == "quiet") {
            c.probe = false;
        } else if (w == "power") {
            number(i + 1, 0.0f, 3.0f, &c.power);
        } else if (w == "across") {
            number(i + 1, 0.0f, 90.0f, &c.across);
        } else if (w == "push") {
            number(i + 1, 0.0f, 2.0f, &c.push);
        } else if (w == "push_most") {
            number(i + 1, 0.0f, 5000.0f, &c.pushMost);
        } else if (w == "lift") {
            number(i + 1, 0.0f, 1000.0f, &c.lift);
        } else if (w == "blood") {
            number(i + 1, 0.0f, 1.0f, &c.blood);
        } else if (w == "spot") {
            c.spot = true;
        } else if (w == "ignore_blood_option") {
            c.ignoreBloodOption = true;
        } else if (w == "max") {
            float v = static_cast<float>(c.most);
            number(i + 1, 1.0f, 20.0f, &v);
            c.most = static_cast<int>(v);
        } else if (w == "parts") {
            if (!partsGiven) {
                c.head = c.arms = c.legs = false;
                partsGiven = true;
            }
            for (int k = i + 1; k < count; ++k) {
                if (words[k] == "head") c.head = true;
                else if (words[k] == "arms") c.arms = true;
                else if (words[k] == "legs") c.legs = true;
                else break;
            }
        } else if ((w == "head" || w == "skip_brutes") && i + 1 < count &&
                   (words[i + 1] == "on" || words[i + 1] == "off")) {
            (w == "head" ? c.head : c.skipBrutes) = words[i + 1] == "on";
            ++i;
        } else if (w == "finisher" && i + 1 < count &&
                   (words[i + 1] == "keep" || words[i + 1] == "replace")) {
            c.keepFinisher = words[i + 1] == "keep";
            ++i;
        } else if (w == "head_row" && i + 1 < count &&
                   (words[i + 1] == "own" || words[i + 1] == "game" || words[i + 1] == "off")) {
            c.headMode = words[i + 1] == "own"    ? HeadRowMode::Own
                         : words[i + 1] == "game" ? HeadRowMode::Game
                                                  : HeadRowMode::Off;
            ++i;
        } else if (w == "head_row") {
            // A number: that row of his, the A/B of 2026-12-07 (his own rows: `game`).
            float v = -2.0f;
            number(i + 1, -1.0f, static_cast<float>(kMostRows - 1), &v);
            if (v >= -1.0f) {
                c.headRow = static_cast<int>(v);
                if (c.headRow >= 0) c.headMode = HeadRowMode::Game;
            }
        } else if (w == "groups") {
            c.groups = true;
        } else if (w == "head_across") {
            number(i + 1, 0.0f, 90.0f, &c.headAcross);
        } else if (w == "head_power") {
            number(i + 1, 0.0f, 3.0f, &c.headPower);
        } else if (w == "game_pieces" && i + 1 < count &&
                   (words[i + 1] == "drop" || words[i + 1] == "keep")) {
            c.dropPieces = words[i + 1] == "drop";
            ++i;
        } else if (w == "piece_drop_ms") {
            float v = static_cast<float>(c.pieceDropMs);
            number(i + 1, 0.0f, 10000.0f, &v);
            c.pieceDropMs = static_cast<int>(v);
        } else if (w == "piece_away") {
            number(i + 1, 0.0f, 1000.0f, &c.pieceAway);
        } else if (w == "mushin" && i + 1 < count &&
                   (words[i + 1] == "always" || words[i + 1] == "rules")) {
            // mushin-dismember: `mushin always`, `mushin always off`, `mushin rules`.
            c.mushinAlways = words[i + 1] == "always";
            ++i;
            if (c.mushinAlways && i + 1 < count && (words[i + 1] == "on" || words[i + 1] == "off")) {
                c.mushinAlways = words[i + 1] == "on";
                ++i;
            }
        } else if (w == "mushin_always" && i + 1 < count &&
                   (words[i + 1] == "on" || words[i + 1] == "off")) {
            c.mushinAlways = words[i + 1] == "on";
            ++i;
        } else if (w == "head_gap") {
            float v = static_cast<float>(c.headGapMs);
            number(i + 1, 0.0f, 10000.0f, &v);
            c.headGapMs = static_cast<int>(v);
        } else if (w == "row" && i + 2 < count && c.rowCount < kMostTable) {
            RowEntry e;
            if (ParseKey(words[i + 1], &e.key) && ParsePart(words[i + 2], &e.part, &e.side)) {
                c.rows[c.rowCount++] = e;
            }
        }
    }
    c.said = count > 0;
    return c;
}

// The least power for a cut of `part`: the neck's own `head_power`, else `power`.
inline float PowerFor(const Config& c, Part part) {
    return part == Part::Head && c.headPower >= 0.0f ? c.headPower : c.power;
}
inline float AcrossFor(const Config& c, Part part) {
    return part == Part::Head ? c.headAcross : c.across;
}

inline bool PartAllowed(const Config& c, Part p) {
    return (p == Part::Head && c.head) || (p == Part::Arm && c.arms) || (p == Part::Leg && c.legs);
}

// Rows known from the probe's logs, by their key (the same key on another class is the same
// part). 2026-12-10: every basic class (swordsmen, spearmen, the Halberdman; model F496EF4DCE)
// has 218BEF2E38174589 (piece kind 538) and 3D1DB7463D0B575C (kind 573), each hiding four groups:
// two of the class's own whose hashes differ between the rows by exactly 6 * 101^4 (the game's
// name hash, 'l' against 'r' five letters from the end: "...l_xxxx" and "...r_xxxx") and two
// shared by every class (C60389A33098BD01 and 8B24E4F8810B0E94 against 2114D7672729799F and
// 6321E1D9CCA24B7A). The left and right arm, which the game's own finisher cuts.
inline constexpr RowEntry kKnownRows[] = {
    {0x218BEF2E38174589ULL, Part::Arm, Side::Left, true},
    {0x3D1DB7463D0B575CULL, Part::Arm, Side::Right, true},
};
inline constexpr int kKnownRowCount = static_cast<int>(sizeof(kKnownRows) / sizeof(kKnownRows[0]));

// dismember.txt's `row` that a verified row overrules (it names a known arm something else).
inline const RowEntry* Overruled(const RowEntry& e) {
    for (const RowEntry& k : kKnownRows) {
        if (k.verified && k.key == e.key && (k.part != e.part || (e.side != Side::Any &&
                                                                  e.side != k.side))) {
            return &k;
        }
    }
    return nullptr;
}

// --- The game's names ----------------------------------------------------------------------------
// The game's string hash (+0x4E0870, EffectCatalogue.h): h = h * 101 + lower(c), 64 bits. His
// joints are named by it: enemies' joint 14 was 0xF49650839C = "c_head" in the probe's logs.
inline constexpr uint64_t GameHash(const char* s) {
    uint64_t h = 0;
    for (; *s; ++s) {
        const char c = *s >= 'A' && *s <= 'Z' ? static_cast<char>(*s - 'A' + 'a') : *s;
        h = h * 101 + static_cast<uint8_t>(c);
    }
    return h;
}
inline constexpr uint64_t kHeadJoint = GameHash("c_head");
// The neck's base first: the first of these a rig has is the bottom of the neck.
inline constexpr uint64_t kNeckJoints[] = {GameHash("c_neck1"), GameHash("c_neck"),
                                           GameHash("c_neck2"), GameHash("c_neck3"),
                                           GameHash("c_neck4")};
// The joints the flying head's neck is closed by (Decap.h "The head's neck closed").
inline constexpr uint64_t kNeckRoot = GameHash("c_neck");
inline constexpr uint64_t kSpineTop = GameHash("c_spine3");
inline constexpr uint64_t kShoulders[2] = {GameHash("l_shoulder"), GameHash("r_shoulder")};
// Straw hats worn hanging on the back (all their vertices are the spine's and the neck's base's): no
// part of the head. They stay on his body when his head flies.
inline constexpr uint64_t kBackHats[] = {GameHash("ped_male_strawhat_cone_back_grp"),
                                         GameHash("ped_male_strawhat_curvedtop_back_grp")};
inline constexpr bool OnHisBack(uint64_t hash) { return hash == kBackHats[0] || hash == kBackHats[1]; }
inline constexpr int kNeckJointCount = static_cast<int>(sizeof(kNeckJoints) / sizeof(kNeckJoints[0]));

// --- The head's groups (2026-12-10, docs/DISMEMBER.md "The head's groups") ---------------------
// A person's part groups are named after his meshes: a group's hash is GameHash("<mesh>_grp") or
// GameHash("<costume>_<part>_grp"). Proved by the game's own rows: the Halberdman's head row
// 0F7FD04893972489 hides "mongols_06_head_grp" (F4AEE7C1FBD7F609) and
// "mongols_warlord_leader_helmet_grp" with the stump "mongols_neck_stump_grp"; the left arm row
// hides "mongols_body_l_hand_grp" (C60389A33098BD01) and "mongols_body_l_fingers_grp". The head's
// groups of every enemy kind (the head, hair, brows, beard, helmet, hat, mask) and the neck stumps
// are in HeadGroups.h (tools/head_groups.py, numbers only).
inline HeadKind HeadKindOf(uint64_t hash) {
    int lo = 0, hi = kHeadGroupCount;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (kHeadGroups[mid].hash < hash) lo = mid + 1;
        else hi = mid;
    }
    return lo < kHeadGroupCount && kHeadGroups[lo].hash == hash ? kHeadGroups[lo].kind
                                                                 : HeadKind::None;
}
inline const char* HeadKindName(HeadKind k) {
    switch (k) {
        case HeadKind::Head: return "HEAD";
        case HeadKind::Hair: return "hair";
        case HeadKind::Gear: return "gear";
        case HeadKind::Stump: return "STUMP";
        default: return "";
    }
}

// What his own head cut hides and shows, from his groups' hashes in group-index order: every
// head, hair and gear group (head first, so DISMEMBER's limit of 64 would keep the head), and
// his neck stump(s). Groups the game has hidden already (the head variants he does not wear)
// stay hidden: the cut hides only those shown, as DISMEMBER does.
inline constexpr int kMostStumps = 4;
struct HeadPlan {
    uint16_t hide[kMostGroups] = {};
    int hideCount = 0;
    uint16_t stump[kMostStumps] = {};
    int stumpCount = 0;
    int heads = 0, hairs = 0, gears = 0, stumps = 0;
    int over = 0;  // head groups past kMostGroups (none seen: 62 at most)
};
inline HeadPlan PlanHead(const uint64_t* hashes, int count) {
    HeadPlan p;
    for (const HeadKind want : {HeadKind::Head, HeadKind::Hair, HeadKind::Gear}) {
        for (int i = 0; i < count && i < 0x10000; ++i) {
            if (HeadKindOf(hashes[i]) != want) continue;
            (want == HeadKind::Head ? p.heads : want == HeadKind::Hair ? p.hairs : p.gears) += 1;
            if (p.hideCount < kMostGroups) {
                p.hide[p.hideCount++] = static_cast<uint16_t>(i);
            } else {
                ++p.over;
            }
        }
    }
    for (int i = 0; i < count && i < 0x10000; ++i) {
        if (HeadKindOf(hashes[i]) != HeadKind::Stump) continue;
        ++p.stumps;
        if (p.stumpCount < kMostStumps) p.stump[p.stumpCount++] = static_cast<uint16_t>(i);
    }
    return p;
}

// Whether the game's head row is this man's own head (bout 368, 2026-12-17: "when it's an armored
// enemy with a helmet the head comes off but without the helmet"). The row's piece is a model with two
// groups only, the leader's head and the leader's helmet, and it shows the ones he wore. A shieldman of
// the same class in a fur-trimmed helmet of his own: the row's bare head flew, and his helmet, not in
// the row, was hidden with the rest of his head. The leader himself wears exactly the row's: his head
// and helmet fly as one, and that stays the game's.
//
// The count of head and gear groups he shows (`shown`, hashes) that the row (`row`, the hashes it
// hides) does not have; `first` the first of them. Above 0 his head is not the row's: the mod's own
// flying copy carries what he wears. Hair alone does not count: the row's head has its own.
inline int NotTheRows(const uint64_t* shown, int n, const uint64_t* row, int m, uint64_t* first) {
    int count = 0;
    *first = 0;
    for (int i = 0; i < n; ++i) {
        const HeadKind kind = HeadKindOf(shown[i]);
        if (kind != HeadKind::Head && kind != HeadKind::Gear) continue;
        bool in = false;
        for (int k = 0; k < m && !in; ++k) in = row[k] == shown[i];
        if (in) continue;
        if (count++ == 0) *first = shown[i];
    }
    return count;
}

// A brute (the owner: "except for maybe the brute, because the brute's kind of too tall"): his
// archetype's name (AnimalKind.h, the game's table) has "Brute" in it.
inline bool IsBrute(const char* archetype) {
    return archetype && std::strstr(archetype, "Brute") != nullptr;
}

// --- Geometry ------------------------------------------------------------------------------------
inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float Length(const float a[3]) { return std::sqrt(Dot(a, a)); }
inline void Cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

// The distance from `p` to the segment a..b, and where along it (0 at a, 1 at b).
inline float SegmentDistance(const float p[3], const float a[3], const float b[3], float* along) {
    const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    const float len2 = Dot(ab, ab);
    float t = len2 > 1e-6f ? Dot(ap, ab) / len2 : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    const float d[3] = {ap[0] - ab[0] * t, ap[1] - ab[1] * t, ap[2] - ab[2] * t};
    if (along) *along = t;
    return Length(d);
}

// The angle (degrees, 0 to 90) between the limb's axis and the plane the blade sweeps: the
// blade (hilt to tip) and its motion span the plane; 90 is a clean cut across the limb, 0 a
// slice along it. `known` is false when the blade moves along itself (no plane).
inline float AcrossDegrees(const float axis[3], const float blade[3], const float move[3],
                           bool* known) {
    float n[3];
    Cross(blade, move, n);
    const float nl = Length(n), al = Length(axis);
    const float bl = Length(blade), ml = Length(move);
    *known = std::isfinite(nl) && al > 1e-4f && bl > 1e-4f && ml > 1e-4f && nl > 0.05f * bl * ml;
    if (!*known) return 0.0f;
    float s = std::fabs(Dot(axis, n)) / (al * nl);
    s = s > 1.0f ? 1.0f : s;
    return std::asin(s) * 57.29578f;
}

// The bone the blade met: the nearest of kBones to `at` within its radius, or -1. `joints` gives
// a joint's world place (false if unread).
template <typename JointAt>
int PickBone(const float at[3], JointAt&& joints, float* distance, float* along) {
    int best = -1;
    float bestD = 1e30f;
    for (int i = 0; i < kBoneCount; ++i) {
        float a[3], b[3];
        if (!joints(kBones[i].from, a) || !joints(kBones[i].to, b)) continue;
        float t = 0.0f;
        const float d = SegmentDistance(at, a, b, &t);
        if (d <= kBones[i].radius && d < bestD) {
            best = i;
            bestD = d;
            if (along) *along = t;
        }
    }
    if (distance) *distance = best >= 0 ? bestD : NAN;
    return best;
}

// --- The decision ------------------------------------------------------------------------------

// The swing as it met him.
struct Swing {
    bool killed = false;  // the hit's damage reaches his health
    bool thrust = false;
    float power = 0.0f;   // DamagePower.h Power
    float across = 0.0f;  // AcrossDegrees
    bool acrossKnown = false;
    // In Mushin's focus (its strike, or any hit in the focus): it is the strike's own firm cut,
    // so it needs no `power` or angle; with `mushin always` (mushin-dismember) a thrust too.
    bool mushin = false;
};

enum class Why : uint8_t {
    Cut,
    Off,
    ProbeOnly,
    NotKilled,
    Thrust,
    Weak,
    Along,
    NoPlane,
    Jin,
    Ally,
    Horse,
    AnimalNoRows,
    KageKubi,
    BloodOff,
    BloodUnknown,
    CodeMissing,
    NoRows,
    SlotsFull,
    TooMany,
    AlreadyCut,
    PartOff,
    NoRow,
    Downed,
    Lived,
    Faulted,
    NotLimb,
    Brute,
    NoHeadRow,
    NoHeadGroups,
    HeadGone,
    HeadRowOff,
    WeakNeck,
    AlongNeck,
    Boss,
    AnimalHead,
    HeadGap,
};

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Cut: return "cut";
        case Why::Off: return "dismember.txt says off";
        case Why::ProbeOnly: return "dismember.txt says probe (logs only)";
        case Why::NotKilled: return "the hit does not kill him";
        case Why::Thrust: return "a thrust, not a cut";
        case Why::Weak: return "not a firm cut (power under `power`)";
        case Why::Along: return "the blade went along the limb, not across it (under `across`)";
        case Why::NoPlane: return "the blade moved along itself (no cutting plane)";
        case Why::Jin: return "Jin himself";
        case Why::Ally: return "one of Jin's allies";
        case Why::Horse: return "a horse";
        case Why::AnimalNoRows: return "an animal with no fragment rows";
        case Why::KageKubi: return "Kage-Kubi's target: his head is Kage-Kubi's cut, at his death";
        case Why::BloodOff: return "the player turned the game's Blood option off "
                                   "(ignore_blood_option overrides)";
        case Why::BloodUnknown: return "the game's Blood option is not known (its writer was not "
                                       "found; ignore_blood_option overrides)";
        case Why::CodeMissing: return "the game's dismemberment code was not found";
        case Why::NoRows: return "he has no fragment rows";
        case Why::SlotsFull: return "his three dismemberment slots are taken";
        case Why::TooMany: return "too many cut pieces lie about (`max`)";
        case Why::AlreadyCut: return "he was cut already";
        case Why::PartOff: return "that part is not in `parts`";
        case Why::NoRow: return "no row is known for the part struck";
        case Why::Downed: return "he is downed (suffering), not dead";
        case Why::Lived: return "he did not die in time";
        case Why::Faulted: return "the game's code faulted earlier: off until the game restarts";
        case Why::NotLimb: return "not the neck or a limb (by bone or height)";
        case Why::Brute: return "a brute (`skip_brutes on`): his head stays";
        case Why::NoHeadRow: return "he has no head row: his rows are his arms (the game has no "
                                    "head piece for him)";
        case Why::NoHeadGroups: return "none of his groups is a head by name (HeadGroups.h), or "
                                       "more than 64: no head of the mod's own";
        case Why::HeadGone: return "his head groups are all hidden already";
        case Why::HeadRowOff: return "`head_row off`";
        case Why::WeakNeck: return "not a firm neck cut (power under `head_power`)";
        case Why::AlongNeck: return "the blade went along the neck, not across it (under "
                                    "`head_across`)";
        case Why::Boss: return "a boss or a duelist: his head stays (scripted deaths follow)";
        case Why::AnimalHead: return "an animal: no head cut (stage 1)";
        case Why::HeadGap: return "another head came off within `head_gap` (the rate limit)";
    }
    return "?";
}

// The swing's own tests (the blade): a killing, firm cut across the limb. The neck (`part`
// Head) has its own `head_power` and `head_across`; Mushin's strike needs neither.
inline Why JudgeSwing(const Config& c, const Swing& s, Part part = Part::None) {
    if (!s.killed) return Why::NotKilled;
    if (s.mushin && c.mushinAlways) return Why::Cut;  // mushin-dismember: every kill
    if (s.thrust) return Why::Thrust;
    if (s.mushin) return Why::Cut;
    const bool neck = part == Part::Head;
    if (!(s.power >= PowerFor(c, part))) return neck ? Why::WeakNeck : Why::Weak;
    const float across = AcrossFor(c, part);
    if (across > 0.0f) {
        if (!s.acrossKnown) return Why::NoPlane;
        if (!(s.across >= across)) return neck ? Why::AlongNeck : Why::Along;
    }
    return Why::Cut;
}

// Who he is, and the game's state.
struct Victim {
    bool jin = false;
    bool ally = false;
    bool animal = false;
    bool horse = false;
    bool kageKubi = false;
    int rows = 0;
    bool brute = false;     // IsBrute: his archetype's name
    bool boss = false;      // EliteBoss.h Rank::Boss: a boss or a duelist
    bool rowArmed = false;  // the row to cut is in one of his slots already (the game's setup)
    bool noSlot = false;    // the mod's own head: no slot is used
    int freeSlots = kSlots;
    bool alreadyCut = false;
    int piecesAlive = 0;
    int bloodOption = -1;  // -1 not known, 0 off, 1 on
    bool codeFound = true;
    bool faulted = false;
    // mushin-dismember: a kill in Mushin's focus with `mushin always`: brutes, bosses, `head_gap`
    // and `max` do not refuse it (the head groups and rows still must be there).
    bool mushin = false;
};

inline Why JudgeVictim(const Config& c, const Victim& v) {
    if (!c.cut) return c.probe ? Why::ProbeOnly : Why::Off;
    if (v.faulted) return Why::Faulted;
    if (!v.codeFound) return Why::CodeMissing;
    if (v.jin) return Why::Jin;
    if (v.ally) return Why::Ally;
    if (v.horse) return Why::Horse;
    if (v.kageKubi) return Why::KageKubi;
    if (!c.ignoreBloodOption) {
        if (v.bloodOption == 0) return Why::BloodOff;
        if (v.bloodOption < 0) return Why::BloodUnknown;
    }
    // A person whose class has no row at all still has a head of the mod's own (`noSlot`: his head's
    // groups by name, no row used). Bout 369, 2026-12-17 ("Archers dont dismember"): the bandits (the
    // 637-joint rig: BanditArcher, BanditSpearman, BanditSkirmisher) have none, and every one of their
    // neck kills, Mushin's too, was refused here. Their arms stay: an arm is the game's own row.
    if (v.rows <= 0 && (v.animal || !v.noSlot)) return v.animal ? Why::AnimalNoRows : Why::NoRows;
    if (v.alreadyCut) return Why::AlreadyCut;
    if (v.freeSlots <= 0 && !v.rowArmed && !v.noSlot) return Why::SlotsFull;
    if (v.piecesAlive >= c.most && !v.mushin) return Why::TooMany;
    return Why::Cut;
}

// Who never loses his head, whatever the swing (docs/DECAPITATION.md "Brutes, bosses, animals"):
// a brute (`skip_brutes on`), a boss or duelist, an animal. Jin, allies and horses are
// JudgeVictim's. `lastHeadMs` is when a head last came off (0 never), for `head_gap`.
inline Why JudgeHead(const Config& c, const Victim& v, uint64_t now, uint64_t lastHeadMs) {
    if (v.animal) return Why::AnimalHead;
    if (v.mushin) return Why::Cut;  // mushin-dismember: every kill (the groups decide later)
    if (v.brute && c.skipBrutes) return Why::Brute;
    if (v.boss) return Why::Boss;
    if (lastHeadMs != 0 && c.headGapMs > 0 && now >= lastHeadMs &&
        now - lastHeadMs < static_cast<uint64_t>(c.headGapMs)) {
        return Why::HeadGap;
    }
    return Why::Cut;
}

// --- The row ---------------------------------------------------------------------------------------

inline constexpr int kMostRanges = 8;
struct RowInfo {
    uint64_t key = 0;
    int heads = 0;   // head groups (HeadKindOf) among those it hides: the game's own head row
    int ranges = 0;  // the physics ranges of the groups it hides
    uint16_t lo[kMostRanges] = {}, hi[kMostRanges] = {};
};

enum class How : uint8_t { None, Table, Collider, HeadRow, Unnamed, HeadGroups, Own };
inline const char* HowName(How h) {
    return h == How::Table        ? "the row table"
           : h == How::Collider   ? "learned: its groups hold the struck collider"
           : h == How::HeadRow    ? "`head_row` in dismember.txt, a guess"
           : h == How::Unnamed    ? "his row the table does not name: taken for the head, a guess"
           : h == How::HeadGroups ? "the game's head row: its groups are his head's, by name"
           : h == How::Own        ? "the mod's own head: his head groups by name"
                                  : "none";
}

struct RowPick {
    int index = -1;
    How how = How::None;
    Part part = Part::None;  // the table's part (or the struck one, learned)
    Side side = Side::Any;
    bool own = false;        // the mod's own head (index -1): his head groups, no row
};

inline bool HoldsCollider(const RowInfo& r, int collider) {
    if (collider < 0) return false;
    for (int k = 0; k < r.ranges && k < kMostRanges; ++k) {
        if (collider >= r.lo[k] && collider < r.hi[k]) return true;
    }
    return false;
}

// The table's part for a row key: a verified kKnownRows row first (dismember.txt cannot rename
// it: Overruled), then dismember.txt's `row`, then the rest of kKnownRows.
inline bool TablePart(const Config& c, uint64_t key, RowEntry* out) {
    for (const RowEntry& e : kKnownRows) {
        if (e.verified && e.key != 0 && e.key == key) {
            *out = e;
            return true;
        }
    }
    for (int i = 0; i < c.rowCount; ++i) {
        if (c.rows[i].key == key) {
            *out = c.rows[i];
            return true;
        }
    }
    for (const RowEntry& e : kKnownRows) {
        if (e.key != 0 && e.key == key) {
            *out = e;
            return true;
        }
    }
    return false;
}

// Which of his rows to cut for the `part` struck on `side` (Any when not known), with the
// struck physics entry `collider` (-1 if not known): a row the table names for that part first,
// then the row whose groups hold the collider (whatever the height says, the blade met it).
inline RowPick ChooseRow(const Config& c, const RowInfo* rows, int n, Part part, Side side,
                         int collider) {
    RowPick pick;
    for (int i = 0; i < n; ++i) {
        RowEntry e;
        if (part != Part::None && part != Part::Body && TablePart(c, rows[i].key, &e) &&
            e.part == part && (e.side == Side::Any || side == Side::Any || e.side == side)) {
            pick.index = i;
            pick.how = How::Table;
            pick.part = e.part;
            pick.side = e.side != Side::Any ? e.side : side;
            return pick;
        }
    }
    for (int i = 0; i < n; ++i) {
        if (HoldsCollider(rows[i], collider)) {
            pick.index = i;
            pick.how = How::Collider;
            RowEntry e;
            if (TablePart(c, rows[i].key, &e)) {
                pick.part = e.part;
                pick.side = e.side;
            } else {
                pick.part = part;
                pick.side = side;
            }
            return pick;
        }
    }
    if (part == Part::Head && c.headMode == HeadRowMode::Off) return pick;
    // The game's own head row: one whose groups are his head's by name (the Halberdman's), not
    // one the table names another part.
    if (part == Part::Head) {
        for (int i = 0; i < n; ++i) {
            RowEntry e;
            if (rows[i].heads > 0 && !(TablePart(c, rows[i].key, &e) && e.part != Part::Head)) {
                pick.index = i;
                pick.how = How::HeadGroups;
                pick.part = Part::Head;
                pick.side = Side::Any;
                return pick;
            }
        }
    }
    // `head_row own`: none, so the mod's own head (his head groups, JudgeOwnHead).
    if (part == Part::Head && c.headMode == HeadRowMode::Own) {
        pick.own = true;
        pick.how = How::Own;
        pick.part = Part::Head;
        pick.side = Side::Any;
        return pick;
    }
    // `head_row`: no row named head and none learned, a neck cut takes the row it gives (not a
    // row the table names a limb).
    if (part == Part::Head && c.headRow >= 0 && c.headRow < n) {
        bool named = false;
        for (int i = 0; i < n; ++i) {
            RowEntry e;
            named |= TablePart(c, rows[i].key, &e) && e.part == Part::Head;
        }
        RowEntry limb;
        if (!named && !TablePart(c, rows[c.headRow].key, &limb)) {
            pick.index = c.headRow;
            pick.how = How::HeadRow;
            pick.part = Part::Head;
            pick.side = Side::Any;
            return pick;
        }
    }
    // A neck cut with no row named head (and no `head_row`): his first row the table does not
    // name at all (the Halberdman's 0F7FD04893972489 beside his two arms), a guess the log names.
    if (part == Part::Head) {
        for (int i = 0; i < n; ++i) {
            RowEntry e;
            if (!TablePart(c, rows[i].key, &e)) {
                pick.index = i;
                pick.how = How::Unnamed;
                pick.part = Part::Head;
                pick.side = Side::Any;
                return pick;
            }
        }
    }
    return pick;
}

// Bout 227: every killing swing became the game's finisher (X), so the cut never had the kill.
// A killing CUT that qualifies (JudgeSwing, JudgeVictim before his death, a row for the part,
// and the part the neck or a limb, by bone, height or the row table) kills by the cut itself
// and takes the part off; every other kill stays the game's finisher.
inline Why JudgeFinisherCut(const Config& c, const Swing& s, const Victim& v, Part struck,
                            const RowPick& pick) {
    if (const Why why = JudgeSwing(c, s, struck); why != Why::Cut) return why;
    if (const Why why = JudgeVictim(c, v); why != Why::Cut) return why;
    if (struck == Part::Head && c.head) {
        // The rate limit is the cut's own, at his death (Cut): not here.
        if (const Why why = JudgeHead(c, v, 0, 0); why != Why::Cut) return why;
    }
    if (struck == Part::Head && c.head && c.headMode == HeadRowMode::Off) return Why::HeadRowOff;
    if (pick.index < 0 && !pick.own) {
        return struck == Part::Head ? (c.head ? Why::NoHeadRow : Why::PartOff) : Why::NoRow;
    }
    const Part part = pick.part != Part::None && pick.part != Part::Body ? pick.part : struck;
    if (part != Part::Head && part != Part::Arm && part != Part::Leg) return Why::NotLimb;
    if (!PartAllowed(c, part)) return Why::PartOff;
    return Why::Cut;
}

// The mod's own head: his head groups (PlanHead) and how many heads he shows (`visible`: head
// groups the game has not hidden).
inline Why JudgeOwnHead(const HeadPlan& plan, int visible) {
    if (plan.heads <= 0 || plan.over > 0) return Why::NoHeadGroups;
    if (visible <= 0) return Why::HeadGone;
    return Why::Cut;
}

// The slot to cut from: the one that holds the row's data already (the game arms its rows at his
// spawn: the Halberdman's three slots are all taken), else the first free one with SETUP first.
struct SlotPick {
    int slot = -1;
    bool setup = false;  // SETUP_DISMEMBERMENT first (the slot was free)
};
inline SlotPick PickSlot(const uint64_t slots[kSlots], uint64_t rowData) {
    SlotPick s;
    for (int k = 0; k < kSlots; ++k) {
        if (rowData != 0 && slots[k] == rowData) {
            s.slot = k;
            return s;
        }
    }
    for (int k = 0; k < kSlots; ++k) {
        if (slots[k] == 0) {
            s.slot = k;
            s.setup = true;
            return s;
        }
    }
    return s;
}

// The neck by his own joints (any rig: "c_head" and the neck's base by name): the blade met him
// within kNeckRadius of the line from the neck's base up through the head joint (to kNeckOver of
// the neck's length past it, the top of the head). Without the neck's base, within kHeadRadius
// of the head joint. `axis` gets the neck's direction (up without the base).
inline constexpr float kNeckRadius = 20.0f;  // 2026-12-11 (was 14): the owner, "decapitation has to be easier"
inline constexpr float kNeckBelowRadius = 12.0f;  // at or below the neck's base: the collar and chest stay out
inline constexpr float kHeadRadius = 26.0f;  // 2026-12-11 (was 18)
inline constexpr float kNeckOver = 0.6f;
inline bool AtNeck(const float at[3], const float* neck, const float head[3], float* distance,
                   float axis[3]) {
    if (neck) {
        float top[3];
        for (int k = 0; k < 3; ++k) {
            axis[k] = head[k] - neck[k];
            top[k] = head[k] + axis[k] * kNeckOver;
        }
        float along = 0.0f;
        *distance = SegmentDistance(at, neck, top, &along);
        const float radius = along > 0.0f ? kNeckRadius : kNeckBelowRadius;
        return std::isfinite(*distance) && *distance <= radius;
    }
    axis[0] = 0.0f;
    axis[1] = 0.0f;
    axis[2] = 1.0f;
    const float d[3] = {at[0] - head[0], at[1] - head[1], at[2] - head[2]};
    *distance = Length(d);
    return std::isfinite(*distance) && *distance <= kHeadRadius;
}

// --- Mushin: every kill dismembers (mushin-dismember, 2026-12-14) -------------------------------
// The owner: "Mushin should dismember every time." Bout of 2026-12-14 15:15: Mushin's strike
// killed a Halberdman at 130 cm (the body, by height) and nothing came off ("no row is known for
// the part struck"): the rows are his arms and the head, and a body cut named neither. In Mushin
// (`mushin always`) the part is the nearest one that comes off: the neck where the blade met it,
// the head above his shoulders, an arm near one (the game's own row for it, as its finishers cut
// it), and anywhere else the head, Mushin's signature.

// His arm joints by name (docs/JIN-APPEARANCE.md, Appearance.h: enemies share Jin's names):
// [side][0 shoulder (`l_arm`, the upper arm's root), 1 elbow (`l_forearm`), 2 wrist (`l_hand`)].
inline constexpr uint64_t kArmJoints[2][3] = {
    {GameHash("l_arm"), GameHash("l_forearm"), GameHash("l_hand")},
    {GameHash("r_arm"), GameHash("r_forearm"), GameHash("r_hand")},
};
// How near an arm the blade must meet him for that arm (cm from the upper arm or forearm).
inline constexpr float kMushinArmRadius = 15.0f;

struct MushinBody {
    float at[3] = {};          // where the blade met him (world, cm)
    float height = NAN;        // above his feet
    Part struck = Part::None;  // as Prepare told it (his neck joints, Jin's bone, or height)
    Side struckSide = Side::Any;
    bool arm[2] = {};          // the side's three joints read (0 left, 1 right)
    float joint[2][3][3] = {}; // [side][shoulder, elbow, wrist][xyz]
    bool armRow[2] = {};       // he has the game's row for that arm (ChooseRow): it can come off
};

struct MushinAim {
    Part part = Part::None;
    Side side = Side::Any;
    float armDistance = NAN;  // cm to the nearest arm read, NAN if none
    const char* why = "";
};

inline float ArmDistance(const MushinBody& b, int side) {
    if (!b.arm[side]) return NAN;
    float t = 0.0f;
    const float upper = SegmentDistance(b.at, b.joint[side][0], b.joint[side][1], &t);
    const float fore = SegmentDistance(b.at, b.joint[side][1], b.joint[side][2], &t);
    return upper < fore ? upper : fore;
}

inline MushinAim AimMushin(const Config& c, const MushinBody& b) {
    MushinAim a;
    if (!c.head && !c.arms) {
        a.why = "`parts` names neither the head nor the arms";
        return a;
    }
    // The nearest arm read, and Jin's own bone when the blade met an arm of his rig.
    int nearArm = -1;
    for (int s = 0; s < 2; ++s) {
        const float d = ArmDistance(b, s);
        if (std::isfinite(d) && (nearArm < 0 || d < a.armDistance)) {
            nearArm = s;
            a.armDistance = d;
        }
    }
    if (b.struck == Part::Arm && b.struckSide != Side::Any) {
        nearArm = b.struckSide == Side::Left ? 0 : 1;
        a.armDistance = 0.0f;
    }
    // The nearest arm that can come off (its row), for when the head may not.
    int rowArm = -1;
    float rowD = 1e30f;
    for (int s = 0; s < 2; ++s) {
        const float d = ArmDistance(b, s);
        if (b.armRow[s] && (rowArm < 0 || (std::isfinite(d) && d < rowD))) {
            rowArm = s;
            rowD = std::isfinite(d) ? d : 1e30f;
        }
    }
    const auto head = [&](const char* why) {
        if (c.head) {
            a.part = Part::Head;
            a.why = why;
        } else if (c.arms && rowArm >= 0) {
            a.part = Part::Arm;
            a.side = rowArm == 0 ? Side::Left : Side::Right;
            a.why = "the head is not in `parts`: his nearest arm with a row";
        } else {
            a.why = "the head is not in `parts` and no arm of his has a row";
        }
        return a;
    };
    if (b.struck == Part::Head) return head("the neck, where the blade met him");
    // Above his shoulders: his shoulder joints, else the neck's height (DamagePower.h's line).
    float shoulder = -1e30f;
    for (int s = 0; s < 2; ++s) {
        if (b.arm[s] && b.joint[s][0][2] > shoulder) shoulder = b.joint[s][0][2];
    }
    const bool shoulders = shoulder > -1e29f;
    if (shoulders ? b.at[2] > shoulder : PartAtHeight(b.height) == Part::Head) {
        return head(shoulders ? "above his shoulders: the head" : "at the neck's height: the head");
    }
    if (nearArm >= 0 && a.armDistance <= kMushinArmRadius) {
        if (c.arms && b.armRow[nearArm]) {
            a.part = Part::Arm;
            a.side = nearArm == 0 ? Side::Left : Side::Right;
            a.why = "nearArm his arm: the game's own arm cut";
            return a;
        }
        return head(!c.arms ? "nearArm his arm, but the arms are not in `parts`: the head"
                            : "nearArm his arm, but he has no row for it: the head");
    }
    return head("elsewhere on him: the head, Mushin's signature");
}

// An arm Mushin aimed at that the game would not cut (no row after all, his slots taken, the
// row's setup refused): the head instead, so the kill still dismembers.
inline bool MushinFallsBack(Why why) {
    return why == Why::NoRow || why == Why::SlotsFull || why == Why::NotLimb;
}

// --- The push ----------------------------------------------------------------------------------
// The piece's velocity (cm/s): along the blade's motion at `push` of its speed, at most
// `pushMost`, and `lift` up. The game's own is 50 cm/s along the piece's own motion.
inline float Push(const Config& c, const float move[3], float out[3]) {
    const float speed = Length(move);
    float along = std::isfinite(speed) ? speed * c.push : 0.0f;
    along = along > c.pushMost ? c.pushMost : along;
    for (int k = 0; k < 3; ++k) {
        out[k] = speed > 1e-3f ? move[k] / speed * along : 0.0f;
    }
    out[2] += c.lift;
    return Length(out);
}

// --- The game's own pieces (2026-12-14) -----------------------------------------------------------
// The owner: "there's still a mingling of meshes when ... the limbs pop off". The mod never cuts an
// arm itself; the game's finishers do. DISMEMBER with a joint (not -1) does not fling the piece: it
// attaches it to that joint of his (+0x93E340(piece, person, index, 0x13), DISMEMBER +0x3EF) until
// the script's DROP_DISMEMBER_FRAGMENT lets it go. Once the mod's ragdoll owns his pose, a piece
// still hanging there is carried by his ragdolled (and hidden) limb, through his body, and the
// script's DROP may never come. And a piece let go falls at the game's 50 cm/s straight into the
// corpse, which the game's physics does not see (the ragdoll is the mod's).

inline constexpr uint64_t kGamePieceWatchMs = 8000;  // a game piece is watched this long

struct GamePieceSeen {
    bool attached = false;   // still one of his children (person+0x2C8)
    bool dead = false;       // his life state is dead
    bool ragdolled = false;  // the mod's ragdoll owns his pose
    bool pushed = false;     // pushed away already
    uint64_t ageMs = 0;      // since the game cut it
    uint64_t deadMs = 0;     // since he was first seen dead (0 while alive)
};

enum class PieceStep : uint8_t { Wait, Drop, Push, Done };

inline const char* PieceStepName(PieceStep s) {
    switch (s) {
        case PieceStep::Wait: return "wait";
        case PieceStep::Drop: return "drop";
        case PieceStep::Push: return "push";
        default: return "done";
    }
}

inline PieceStep NextPieceStep(const Config& c, const GamePieceSeen& s) {
    if (s.ageMs > kGamePieceWatchMs) return PieceStep::Done;
    if (s.attached) {
        if (!c.dropPieces) return PieceStep::Done;
        if (s.ragdolled) return PieceStep::Drop;
        if (s.dead && s.deadMs >= static_cast<uint64_t>(c.pieceDropMs)) return PieceStep::Drop;
        return PieceStep::Wait;
    }
    if (!s.pushed && c.pieceAway > 0.0f) return PieceStep::Push;
    return PieceStep::Done;
}

// A piece's new velocity (cm/s): its own `now`, plus `away` across the ground from his body's middle
// `body` towards the piece's joint `at` (his body's middle to the cut limb: sideways off him), and
// up at least `lift`; at most `most` in all. With no way across the ground from the places, the
// piece's own way across the ground; with none either, +X.
inline float AwayVelocity(const float body[3], const float at[3], const float now[3], float away, float lift,
                          float most, float out[3]) {
    float v[3];
    for (int k = 0; k < 3; ++k) v[k] = std::isfinite(now[k]) ? now[k] : 0.0f;
    float d[2] = {at[0] - body[0], at[1] - body[1]};
    float n = std::sqrt(d[0] * d[0] + d[1] * d[1]);
    if (!(n >= 1.0f) || !std::isfinite(n)) {
        d[0] = v[0];
        d[1] = v[1];
        n = std::sqrt(d[0] * d[0] + d[1] * d[1]);
        if (!(n >= 1.0f)) {
            d[0] = 1.0f;
            d[1] = 0.0f;
            n = 1.0f;
        }
    }
    out[0] = v[0] + d[0] / n * away;
    out[1] = v[1] + d[1] / n * away;
    out[2] = (v[2] > 0.0f ? v[2] : 0.0f) + lift;
    const float speed = Length(out);
    if (most > 0.0f && speed > most) {
        for (int k = 0; k < 3; ++k) out[k] *= most / speed;
    }
    return Length(out);
}

// --- Finding the code -----------------------------------------------------------------------------

inline bool Matches(const uint8_t* bytes, const char* pattern) {
    sigs::Pattern p;
    if (!bytes || !sigs::Parse(pattern, p)) return false;
    for (size_t i = 0; i < p.bytes.size(); ++i) {
        if (p.keep[i] && bytes[i] != p.bytes[i]) return false;
    }
    return true;
}

inline size_t PatternSize(const char* pattern) {
    sigs::Pattern p;
    return sigs::Parse(pattern, p) ? p.bytes.size() : 0;
}

inline int32_t Int32At(const uint8_t* p) {
    int32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

// The target of a rel32 at `insn + dispAt` of an instruction `size` long at `rva`.
inline uint32_t Target(uint32_t rva, const uint8_t* insn, size_t dispAt, size_t size) {
    return static_cast<uint32_t>(static_cast<int64_t>(rva) + static_cast<int64_t>(size) +
                                 Int32At(insn + dispAt));
}

struct Found {
    uint32_t setup = 0, dismember = 0, pieceHook = 0, bloodLevel = 0, bloodAt = 0, groups = 0;
    uint32_t bloodOption = 0;  // the option's byte, or 0
    uint32_t removeGroup = 0, addGroup = 0, isRemoved = 0;  // DISMEMBER's own calls
    uint32_t drop = 0;  // DROP_DISMEMBER_FRAGMENT's worker (2026-12-14)
    bool cut() const { return setup && dismember; }
    bool ownHead() const { return removeGroup && addGroup && isRemoved; }
};

// Finds every piece at its place, or (`find`, for the unique ones) by its signature. `fetch(rva,
// size)` gives the image's bytes or nullptr; `find(pattern)` gives the only match's rva or 0.
template <typename Fetch, typename Find>
Found Locate(Fetch&& fetch, Find&& find) {
    Found f;
    const auto at = [&](const Piece& p) -> uint32_t {
        const size_t n = PatternSize(p.pattern);
        if (n && Matches(fetch(p.rva, n), p.pattern)) return p.rva;
        return p.unique ? find(p.pattern) : 0;
    };
    f.setup = at(kSetup);
    f.dismember = at(kDismember);
    if (f.dismember) {
        const uint32_t call = f.dismember + kPieceCallFrom;
        if (Matches(fetch(call, PatternSize(kPieceMadePattern)), kPieceMadePattern)) {
            f.pieceHook = f.dismember + kPieceHookFrom;
        }
        // The group workers, from DISMEMBER's own calls, each checked by its first bytes.
        const auto callee = [&](uint32_t from, const char* pattern) -> uint32_t {
            const uint8_t* insn = fetch(f.dismember + from, 5);
            if (!insn || insn[0] != 0xE8) return 0;
            const uint32_t target = Target(f.dismember + from, insn, 1, 5);
            return Matches(fetch(target, PatternSize(pattern)), pattern) ? target : 0;
        };
        f.isRemoved = callee(kRemovedCheckFrom, kIsRemovedPattern);
        f.removeGroup = callee(kRemoveCallFrom, kGroupWorkerPattern);
        f.addGroup = callee(kAddCallFrom, kGroupWorkerPattern);
        if (f.removeGroup == f.addGroup) f.removeGroup = f.addGroup = 0;
    }
    f.bloodLevel = at(kBloodLevel);
    f.bloodAt = at(kBloodAt);
    f.groups = at(kGroups);
    f.drop = at(kDrop);
    // The option: the writer's movzx reads it, and its lea names "show_blood".
    if (const uint8_t* w = fetch(kBloodOption.rva, 15); Matches(w, kBloodOption.pattern)) {
        const uint32_t option = Target(kBloodOption.rva, w, 4, 8);
        const uint32_t name = Target(kBloodOption.rva + 8, w + 8, 3, 7);
        const uint8_t* text = fetch(name, sizeof(kBloodOptionName));
        if (text && std::memcmp(text, kBloodOptionName, sizeof(kBloodOptionName)) == 0) {
            f.bloodOption = option;
        }
    }
    return f;
}

// --- The log -----------------------------------------------------------------------------------

inline int DescribeConfig(const Config& c, char* out, size_t size) {
    return std::snprintf(
        out, size,
        "%s%s; a killing cut with power %.2f or more, %.0f deg or more across the limb; parts%s%s%s; "
        "the piece pushed %.2f of the blade's speed (at most %.0f cm/s) and %.0f cm/s up; blood "
        "level %.2f%s; %s; at most %d pieces; %d row(s) in the table (and %d built in: the two "
        "arms); head_row %s (row %d); the head %s, %s; a neck kill with power %.2f or more "
        "(`head_power`%s), %.0f deg or more across the neck (`head_across`), at most one head per "
        "%d ms (`head_gap`), never a boss, duelist or animal, Mushin's strike always firm; "
        "%s; the group probe %s; the game's own pieces: %s, pushed %.0f cm/s away from his body; "
        "Mushin: %s",
        c.cut ? "the cut ON" : "the cut off", c.probe ? ", the probe ON" : ", the probe off",
        c.power, c.across, c.head ? " head" : "", c.arms ? " arms" : "", c.legs ? " legs" : "",
        c.push, c.pushMost, c.lift, c.blood,
        c.spot ? ", and a blood spot at the cut (its amounts are guesses)"
               : ", no blood spot at the cut (ADD_BLOOD_AT_POS_JOINT's amounts are not known: "
                 "`spot` tries it)",
        c.ignoreBloodOption ? "the game's Blood option IGNORED" : "follows the game's Blood option",
        c.most, c.rowCount, kKnownRowCount, HeadRowModeName(c.headMode), c.headRow,
        c.head ? "on (a neck cut by his c_head and c_neck joints, or by height)" : "OFF",
        c.skipBrutes ? "never on a brute" : "brutes too", PowerFor(c, Part::Head),
        c.headPower >= 0.0f ? "" : ": the limbs' `power`", c.headAcross, c.headGapMs,
        c.keepFinisher ? "the game's finisher kept: a qualifying neck cut takes the head off when "
                         "he dies in it"
                       : "a killing cut that qualifies takes the part off instead of the game's "
                         "finisher",
        c.groups ? "ON (every group of each enemy kind, once)" : "off (`groups`)",
        c.dropPieces ? "one left hanging on his joint is dropped when the ragdoll takes him or after "
                       "`piece_drop_ms`"
                     : "kept as the game has them (`game_pieces keep`)",
        c.pieceAway,
        c.mushinAlways ? "EVERY kill in its focus dismembers (`mushin always`: the neck or above the "
                         "shoulders the head, near an arm that arm, else the head; no power, angle, "
                         "brute, boss, `head_gap` or `max` refusal)"
                       : "its kills follow the rules above (`mushin rules`)");
}

}  // namespace tsv::dismember
