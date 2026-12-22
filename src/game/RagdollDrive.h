#pragma once

// The ragdoll's game side, its pure part (docs/RAGDOLL.md phase B3, 2026-12-08). RagdollGame.cpp
// reads and writes the game; everything it decides is here, so ragdoll_drive_selftest can test it:
//
// - ragdoll.txt's words (off without the file; `probe` simulates and logs, writes nothing; `on`
//   writes the ragdoll's pose into the corpse's model pose at the pose hook).
// - Whether a death gets a ragdoll (the gates: the switch, the distance, the live cap, a finisher's
//   pair move, the rig).
// - The rig's tree: the job's parent table checked, each joint's owner (the nearest role at or
//   above it), and the role map checked against the tree (each body's joint under its parent's).
// - The write: for each role, the move from the clip's pose to the ragdoll's, in model space
//   (W x Old^-1 x New x W^-1, row vectors), applied to every joint the role owns. A joint above
//   the pelvis (the root) keeps the clip.
// - The clock: the world's dt (the game's time scale, Mushin's x0.10 included), none across a
//   stall (a pause, a cutscene, no focus), never a catch-up.
// - The ground: a 3x3 grid of rays as a Ground::Field, holes filled.
// - The write check: the palette's pelvis after the hook against what was written; a write that
//   does not stick gives the body back to the game.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "game/DeathProbe.h"  // NextWord, NumberWord
#include "game/KillShape.h"   // ActOf (`act <word>`)
#include "game/Ragdoll.h"
#include "game/RagdollRig.h"

namespace tsv::ragdoll {

inline constexpr char kSwitchName[] = "ragdoll";
inline constexpr uint32_t kMostRigJoints = 2048;
inline constexpr int kMostOrdinary = 6;  // `max`: corpses the ragdoll moves, and live moments
// Bodies in pieces (slice.txt `kill`, SliceKill.h kMostInPieces) have places of their own beside them: they are never
// handed back, so they must not take a new death's.
inline constexpr int kMostLive = kMostOrdinary + 8;

// --- ragdoll.txt ---------------------------------------------------------------------------------

enum class Mode : uint8_t { Off, Probe, On };
inline const char* ModeName(Mode m) {
    return m == Mode::On ? "ON (writes the corpse's pose)"
           : m == Mode::Probe ? "PROBE (simulates and logs, writes nothing)"
                              : "off";
}

// ragdoll.txt: "probe" (the default with the file), "on", "off"; "max 6" (live ragdolls, 1-6; bodies in pieces are not counted),
// "range 30" (m), "blend 150" (ms from the clip to the ragdoll), "gravity 13" (m/s2),
// "substeps 8", "stall 250" (ms without a job that counts as a stall: no step across it),
// "hit 1" (the killing blow's impulse, x), "quiet" (no per-ragdoll 1 s lines), "live" (a hard
// head punch ragdolls a living enemy for a moment, LiveRagdoll.h), "live_hold 0.45" (s);
// 2026-12-18 (RagdollAlive.h): "impulse 1.35", "lift 0.45", "spin 1" (the dramatic death),
// "push 1", "corpse_cut 350" (cm/s), "keep 15" (m) (the corpse that stays a ragdoll);
// 2026-12-22 (KillShape.h): "acts on|off", "act kneel|fold|sit|arch|timber|turn|reach|give".
struct Switch {
    Mode mode = Mode::Off;
    int most = 6;  // 4 until 2026-12-11 (the owner: more bodies thrown around); a slot is ~40 us a step
    float range = 3000.0f;  // cm
    float blendMs = 150.0f;
    float gravity = 13.0f;  // 9.81 until 2026-12-11: true g read floaty at the game's scale (the owner tried 16)
    int substeps = 8;
    float stall = 0.25f;  // s
    float hit = 1.0f;
    bool quiet = false;
    // `live`: a hard head punch (HeadKnock.h Knock) ragdolls a LIVING enemy for a moment over the
    // game's own Stun reaction, then gives him back to it (LiveRagdoll.h, docs/LIVE-RAGDOLL.md).
    bool live = false;
    float liveHold = 0.45f;  // s at full weight (`live_hold`)
    // 2026-12-18 (RagdollAlive.h, the owner: "a bit more action dramatic", and the corpse stays a
    // ragdoll after death). The dramatic death: `impulse` (the blow's push and throw, x), `lift` (of
    // the throw, up), `spin` (the turn a cut across gives the whole body, x). The live corpse: `push`
    // (how hard the blade, hands, feet and other bodies move it, x; 0 never), `corpse_cut` (the
    // blade's cm/s that cuts a corpse's neck or arm; 0 never), `keep` (m: the corpses kept live
    // within it; a slot wanted goes first to one beyond it).
    float impulse = 1.35f;
    float lift = 0.45f;
    float spin = 1.0f;
    float push = 1.0f;
    float corpseCut = 350.0f;  // cm/s
    float keep = 1500.0f;      // cm
    // 2026-12-22 (KillShape.h, docs/OWN-KILLS.md): a man killed by the player's own blade dies an act chosen
    // from the blow (`acts on|off`); `act <word>` makes every one of them that act (-1: chosen).
    bool acts = true;
    int act = -1;
    bool operator==(const Switch&) const = default;
};

inline Switch ParseSwitch(bool exists, const std::string& text) {
    Switch s;
    if (!exists) return s;
    s.mode = Mode::Probe;
    size_t at = 0;
    std::string word, value;
    while (deathprobe::NextWord(text, &at, &word)) {
        float v = 0.0f;
        const auto number = [&](float lo, float hi) {
            const size_t back = at;
            if (deathprobe::NextWord(text, &at, &value) && deathprobe::NumberWord(value, lo, hi, &v)) return true;
            at = back;
            return false;
        };
        if (word == "off") s.mode = Mode::Off;
        else if (word == "on") s.mode = Mode::On;
        else if (word == "probe") s.mode = Mode::Probe;
        else if (word == "quiet") s.quiet = true;
        else if (word == "max" && number(1.0f, static_cast<float>(kMostOrdinary))) s.most = static_cast<int>(v);
        else if (word == "range" && number(1.0f, 100.0f)) s.range = v * 100.0f;
        else if (word == "blend" && number(0.0f, 2000.0f)) s.blendMs = v;
        else if (word == "gravity" && number(1.0f, 30.0f)) s.gravity = v;
        else if (word == "substeps" && number(1.0f, 16.0f)) s.substeps = static_cast<int>(v);
        else if (word == "stall" && number(50.0f, 2000.0f)) s.stall = v / 1000.0f;
        else if (word == "hit" && number(0.0f, 4.0f)) s.hit = v;
        else if (word == "live") s.live = true;
        else if (word == "live_hold" && number(0.0f, 3.0f)) s.liveHold = v;
        else if (word == "impulse" && number(0.0f, 3.0f)) s.impulse = v;
        else if (word == "lift" && number(0.0f, 1.5f)) s.lift = v;
        else if (word == "spin" && number(0.0f, 3.0f)) s.spin = v;
        else if (word == "push" && number(0.0f, 3.0f)) s.push = v;
        else if (word == "corpse_cut" && number(0.0f, 3000.0f)) s.corpseCut = v;
        else if (word == "keep" && number(2.0f, 100.0f)) s.keep = v * 100.0f;
        else if (word == "acts" || word == "act") {
            // Its own value only: any other word after it is read as a word of its own.
            const size_t back = at;
            if (!deathprobe::NextWord(text, &at, &value)) continue;
            const int act = word == "act" ? killshape::ActOf(value) : -1;
            if (act >= 0) s.act = act;
            else if (word == "acts" && (value == "on" || value == "off")) s.acts = value == "on";
            else at = back;
        }
    }
    return s;
}

inline int DescribeSwitch(const Switch& s, char* out, size_t size) {
    if (s.mode == Mode::Off) return std::snprintf(out, size, "off");
    return std::snprintf(out, size,
                         "%s: deaths within %.0f m, at most %d at once, blend %.0f ms, gravity %.2f "
                         "m/s2, %d substeps, a stall after %.0f ms, the blow x%.2f%s%s; the death's impulse "
                         "x%.2f, lift %.2f, spin x%.2f; corpses kept within %.0f m, pushed x%.2f, cut at %.0f cm/s; "
                         "your own kills die %s%s",
                         ModeName(s.mode), s.range / 100.0f, s.most, s.blendMs, s.gravity, s.substeps,
                         s.stall * 1000.0f, s.hit, s.quiet ? ", quiet" : "",
                         s.live ? "; LIVE: a hard head punch ragdolls a living enemy for a moment" : "", s.impulse,
                         s.lift, s.spin, s.keep / 100.0f, s.push, s.corpseCut,
                         !s.acts ? "as before (acts off)" : s.act >= 0 ? "one act, forced: " : "an act chosen from the blow",
                         s.acts && s.act >= 0 ? killshape::Def(static_cast<killshape::Act>(s.act)).word : "");
}

// The solver's tuning from the switch.
inline Config ConfigOf(const Switch& s) {
    Config c;
    c.substeps = s.substeps;
    c.gravity = V3(0.0f, 0.0f, -s.gravity);
    return c;
}

// --- Whether a death gets a ragdoll ------------------------------------------------------------------

enum class Skip : uint8_t { None, Off, NotDead, Far, Full, Finisher, Ally, NoRig, NoJin };
inline const char* SkipName(Skip s) {
    switch (s) {
        case Skip::None: return "taken";
        case Skip::Off: return "ragdoll.txt is off";
        case Skip::NotDead: return "downed or already dead";
        case Skip::Far: return "too far";
        case Skip::Full: return "the live ragdolls are at the cap";
        case Skip::Finisher: return "a finisher's pair move has him";
        case Skip::Ally: return "an ally or an animal";
        case Skip::NoRig: return "his rig is not mapped";
        case Skip::NoJin: return "Jin's rig is not known (the role hashes)";
    }
    return "?";
}

struct Death {
    int from = -1, to = -1;   // life states (Suffering.h: 0 alive, 2 downed and NOT dead, 3 dead)
    float distance = 0.0f;    // cm from Jin (NAN: not known)
    int live = 0;             // ragdolls running now, without the bodies in pieces
    bool finisher = false;    // a finisher or a pair move has him
    bool allyOrAnimal = false;
};
// Only the truly dead (3). Until 2026-12-17 a man downed (2) by a killing hit of the mod's was taken
// too, as if dying: the game kept him alive and moaning somewhere else (bout 368, Suffering.h).
inline Skip Judge(const Switch& s, const Death& d) {
    if (s.mode == Mode::Off) return Skip::Off;
    if (d.allyOrAnimal) return Skip::Ally;
    if (d.to != 3 || d.from < 0 || d.from >= 3) return Skip::NotDead;
    if (std::isfinite(d.distance) && d.distance > s.range) return Skip::Far;
    if (d.finisher) return Skip::Finisher;
    if (d.live >= s.most) return Skip::Full;
    return Skip::None;
}

// --- The leash (2026-12-11) ------------------------------------------------------------------------------
// Ragdoll::Leash: a corpse's pelvis over kLeashM along the ground from the clip's is calmed (its
// speed away taken out, the rest halved each job), so a blow-up never reaches the 6 m sanity check
// that gives the body back. The throw carries him about 2 m.
inline constexpr float kLeashM = 3.0f;
inline constexpr float kLeashKeep = 0.5f;

// --- Freeing slots (2026-12-11) --------------------------------------------------------------------------
//
// The live test of 2026-12-11: "NOT taken, the live ragdolls are at the cap" twice while the four
// slots held corpses that wrote nothing, and a slot came free only for a corpse asleep beyond the
// whole range (30 m). Now, when the cap is full, a corpse that writes nothing (its tree refused, or
// `probe`) gives its slot first (the oldest), else the farthest asleep corpse beyond kFreeFarCm.
// And an asleep corpse beyond kReleaseFarCm gives its slot back on its own, cap or not.
inline constexpr float kFreeFarCm = 800.0f;
inline constexpr float kReleaseFarCm = 2000.0f;
struct SlotView {
    bool used = false, live = false, asleep = false;
    bool judged = false;  // its tree was tried (the first jobs ran)
    bool writes = false;  // `on` and its tree read
    bool leaving = false;  // going back to the game already (eased, RagdollAlive.h HandBack)
    float distanceCm = NAN;
    double start = 0.0;
};
// The slot to free for a new death, or -1.
inline int SlotToFree(const SlotView* v, int n) {
    int best = -1;
    for (int i = 0; i < n; ++i) {
        if (!v[i].used || v[i].live || v[i].leaving || !v[i].judged || v[i].writes) continue;
        if (best < 0 || v[i].start < v[best].start) best = i;
    }
    if (best >= 0) return best;
    for (int i = 0; i < n; ++i) {
        if (!v[i].used || v[i].live || v[i].leaving || !v[i].asleep || !(v[i].distanceCm > kFreeFarCm)) continue;
        if (best < 0 || v[i].distanceCm > v[best].distanceCm) best = i;
    }
    return best;
}
inline bool ReleaseFar(const SlotView& v) { return v.used && !v.live && v.asleep && v.distanceCm > kReleaseFarCm; }

// --- The rig's tree -----------------------------------------------------------------------------------

// The job's parent table: entry 0 a root (-1 or 0), every other entry -1 (a root, at most 8) or a
// joint before it. Strict order lets one pass find each joint's owner.
inline bool ParentsValid(const int32_t* parents, uint32_t count) {
    if (!parents || count < 2 || count > kMostRigJoints) return false;
    if (parents[0] != -1 && parents[0] != 0) return false;
    int roots = 1;
    for (uint32_t j = 1; j < count; ++j) {
        const int32_t p = parents[j];
        if (p == -1) {
            if (++roots > 8) return false;
            continue;
        }
        if (p < 0 || static_cast<uint32_t>(p) >= j) return false;
    }
    return true;
}

// A parent table read from the game as raw bytes: int32 entries when they make a tree in order,
// else int16 ones (`bytes` may hold only count * 2). The width (32 or 16), or 0 when neither is a
// tree. The probe of 2026-12-08: the job's [job+0xB0] table had 4 entries on every 653-joint
// enemy (it is a rope's), so RagdollGame.cpp also looks in the rig's header (RIG_PARENTS).
inline int ParentsFrom(const void* raw, size_t bytes, uint32_t count, int32_t* out) {
    if (!raw || !out || count < 2 || count > kMostRigJoints) return 0;
    if (bytes >= static_cast<size_t>(count) * 4) {
        std::memcpy(out, raw, static_cast<size_t>(count) * 4);
        if (ParentsValid(out, count)) return 32;
    }
    if (bytes >= static_cast<size_t>(count) * 2) {
        const auto* narrow = static_cast<const int16_t*>(raw);
        for (uint32_t j = 0; j < count; ++j) {
            int16_t v;
            std::memcpy(&v, narrow + j, sizeof(v));
            out[j] = v;
        }
        if (ParentsValid(out, count)) return 16;
    }
    return 0;
}

// `a` is `b` or above it.
inline bool Above(const int32_t* parents, uint32_t count, int a, int b) {
    for (int j = b, guard = 0; j >= 0 && static_cast<uint32_t>(j) < count && guard < 4096; ++guard) {
        if (j == a) return true;
        const int p = parents[j];
        if (p == j) return false;
        j = p;
    }
    return false;
}

// Each joint's owner: the role whose joint is the nearest at or above it, or -1 (the root and what
// is above the pelvis). False when the tree does not fit the roles: each body's joint must be under
// its parent body's, and each carried role (the skull, the hands, the feet) under its body's joint.
inline bool Owners(const int32_t* parents, uint32_t count, const RigMap& rig, int8_t* owner) {
    if (!owner || !ParentsValid(parents, count) || rig.joints != count || !Complete(rig)) return false;
    int8_t roleAt[kMostRigJoints];
    for (uint32_t j = 0; j < count; ++j) roleAt[j] = -1;
    for (int r = 0; r < kRoles; ++r) {
        const int j = rig.role[r];
        if (j < 0) continue;
        if (roleAt[j] >= 0) return false;  // two roles on one joint
        roleAt[j] = static_cast<int8_t>(r);
    }
    for (int i = 1; i < kBodies; ++i) {
        const int parentJoint = rig.role[kBodyDefs[kBodyDefs[i].parent].joint];
        const int joint = rig.role[kBodyDefs[i].joint];
        if (!Above(parents, count, parentJoint, joint) || parentJoint == joint) return false;
    }
    for (int c = 0; c < kCarriedCount; ++c) {
        const int bodyJoint = rig.role[kBodyDefs[kCarried[c].body].joint];
        const int carried = rig.role[kCarried[c].role];
        if (!Above(parents, count, bodyJoint, carried) || bodyJoint == carried) return false;
    }
    for (uint32_t j = 0; j < count; ++j) {
        if (roleAt[j] >= 0) owner[j] = roleAt[j];
        else owner[j] = parents[j] >= 0 ? owner[parents[j]] : static_cast<int8_t>(-1);
    }
    return true;
}

// --- The tree by Jin's names (2026-12-11) -------------------------------------------------------------
//
// The live test of 2026-12-11 (13:34-13:36, 7 corpses on 653- and 650-joint rigs): "the job's
// parent table has 4 entries, not 653 / 650; none in the rig's header" every time, so nothing
// was written. [job+0xB0] / [job+0xF4] is a rope's table (LIVE-RAGDOLL.md), and the rig header's
// first 0x100 bytes hold no pointer to a tree in order. The hierarchy is not needed as such: only
// each joint's owner (the nearest role at or above it) is, and that follows from the joint ORDER.
//
// Jin's rig is in depth-first order: in his GLB skin (BONE-MAP.md, the live palette's order) no
// parent comes after its child and every role's descendants are one block [role .. last]
// (kJinRoleLast). An enemy's rig shares most of Jin's joint names (hashes; BoneGive.h uses
// the same blocks by name) and adds its own (a helmet, a beard: the 656-joint rig's head block is
// 523 joints, 41 of them its own). So each role's block on HIS rig is found by name: it starts
// at his role joint and ends before the first joint after it named as one of Jin's OUTSIDE Jin's
// block. Every joint of his named as one of Jin's inside the block must then lie in it, the blocks
// must nest, and the tree built from them (each joint's parent the innermost role whose block
// holds it, else the root) must fit the roles (Owners). His own joints go with the block they
// sit in, as depth-first order puts them.

// The last joint of each role's block on Jin's rig (GLB skin 13; Ragdoll.h's role order).
inline constexpr int16_t kJinRoleLast[kRoles] = {636, 594, 590, 493, 493, 537, 537, 537, 585,
                                                 585, 585, 615, 611, 600, 636, 632, 621};

enum class BlockWhy : uint8_t { Ok, Input, Outside, Crossed, Tree };
inline const char* BlockWhyName(BlockWhy w) {
    switch (w) {
        case BlockWhy::Ok: return "the blocks fit";
        case BlockWhy::Input: return "no rig, no Jin, or a role not mapped";
        case BlockWhy::Outside: return "a joint named as one of Jin's in a role's block lies outside his block";
        case BlockWhy::Crossed: return "two roles' blocks cross (not nested)";
        case BlockWhy::Tree: return "the tree from the blocks does not fit the roles";
    }
    return "?";
}

struct Blocks {
    BlockWhy why = BlockWhy::Input;
    int role = -1;   // the failing role (or -1)
    int joint = -1;  // the failing joint of his (or -1)
    int16_t last[kRoles] = {};
    int own = 0;     // his joints named as none of Jin's
    // His joints named as one of Jin's root-level joints (outside Jin's pelvis block: the sockets on
    // the root, 637-654 on Jin): they end no block and stay on the clip (OwnersByBlocks).
    uint8_t rootLevel[kMostRigJoints] = {};
    int rootLevels = 0;
    bool ok() const { return why == BlockWhy::Ok; }
};

// Each joint of his, as Jin's index (-1: his own). `jin` holds Jin's jinCount hashes.
inline std::vector<int16_t> JinIndexOf(const uint64_t* his, uint32_t count, const uint64_t* jin, uint32_t jinCount) {
    std::vector<std::pair<uint64_t, int16_t>> sorted;
    sorted.reserve(jinCount);
    for (uint32_t i = 0; i < jinCount; ++i) sorted.emplace_back(jin[i], static_cast<int16_t>(i));
    std::sort(sorted.begin(), sorted.end());
    std::vector<int16_t> out(count, static_cast<int16_t>(-1));
    for (uint32_t i = 0; i < count; ++i) {
        const auto it = std::lower_bound(sorted.begin(), sorted.end(), std::make_pair(his[i], static_cast<int16_t>(-1)));
        if (it != sorted.end() && it->first == his[i]) out[i] = it->second;
    }
    return out;
}

// His blocks by Jin's names (above). `rig`: his roles (MapByHash); `jinRig` and `jinLast`: Jin's
// roles and each role's block end.
inline Blocks BlocksByName(const uint64_t* his, uint32_t count, const RigMap& rig, const uint64_t* jin,
                           uint32_t jinCount, const RigMap& jinRig, const int16_t* jinLast) {
    Blocks b;
    if (!his || !jin || !jinLast || count < 2 || count > kMostRigJoints || jinCount > kMostRigJoints ||
        rig.joints != count || jinRig.joints != jinCount || !Complete(rig) || !Complete(jinRig)) {
        return b;
    }
    const std::vector<int16_t> ji = JinIndexOf(his, count, jin, jinCount);
    // 2026-12-11 14:26: the 637-joint bandit rig has some of Jin's root sockets before its right
    // leg's tail ("a joint named as one of Jin's in a role's block lies outside his block (pelvis,
    // joint 633)"). A root-level name says nothing of the blocks around it.
    const int pelvisFirst = jinRig.role[kPelvis], pelvisLast = jinLast[kPelvis];
    std::vector<int16_t> named(ji);
    for (uint32_t i = 0; i < count; ++i) {
        b.own += ji[i] < 0 ? 1 : 0;
        if (ji[i] >= 0 && (ji[i] < pelvisFirst || ji[i] > pelvisLast)) {
            b.rootLevel[i] = 1;
            ++b.rootLevels;
            named[i] = -1;
        }
    }
    for (int r = 0; r < kRoles; ++r) {
        const int a = rig.role[r], jr = jinRig.role[r], e = jinLast[r];
        if (a < 0 || jr < 0 || e < jr || static_cast<uint32_t>(e) >= jinCount || ji[a] != jr) {
            b.role = r;
            return b;
        }
        uint32_t end = count;
        for (uint32_t i = static_cast<uint32_t>(a) + 1; i < count; ++i) {
            if (named[i] >= 0 && (named[i] < jr || named[i] > e)) {
                end = i;
                break;
            }
        }
        for (uint32_t i = 0; i < count; ++i) {
            if (named[i] >= jr && named[i] <= e && (i < static_cast<uint32_t>(a) || i >= end)) {
                b.why = BlockWhy::Outside;
                b.role = r;
                b.joint = static_cast<int>(i);
                return b;
            }
        }
        b.last[r] = static_cast<int16_t>(end - 1);
    }
    for (int r = 0; r < kRoles; ++r) {
        for (int q = 0; q < kRoles; ++q) {
            const int a1 = rig.role[r], l1 = b.last[r], a2 = rig.role[q], l2 = b.last[q];
            if (a1 < a2 && a2 <= l1 && l2 > l1) {
                b.why = BlockWhy::Crossed;
                b.role = q;
                b.joint = a2;
                return b;
            }
        }
    }
    b.why = BlockWhy::Ok;
    return b;
}

// The tree the blocks make: each joint's parent the innermost role whose block holds it (a role's
// own joint: the next one out), else the root 0. Owners() then checks it against the roles.
inline bool TreeFromBlocks(const Blocks& b, const RigMap& rig, uint32_t count, int32_t* parents) {
    if (!b.ok() || !parents || count < 2 || rig.joints != count) return false;
    parents[0] = -1;
    for (uint32_t j = 1; j < count; ++j) {
        if (b.rootLevel[j]) {  // one of Jin's root sockets: on the root, as on Jin
            parents[j] = 0;
            continue;
        }
        int best = -1;
        for (int r = 0; r < kRoles; ++r) {
            const int a = rig.role[r];
            if (a >= 0 && static_cast<uint32_t>(a) < j && j <= static_cast<uint32_t>(b.last[r]) && a > best) best = a;
        }
        parents[j] = best >= 0 ? best : 0;
    }
    return ParentsValid(parents, count);
}

// The pose check of the owners at the first job (`joints`: the game's model pose, cm): how many
// owned joints lie over `reachCm` from their owner's joint; `worst` / `worstCm` the farthest.
// On Jin's own rig and pose the farthest is 107 cm (his 9 from the abdomen's 5).
inline constexpr float kOwnReachCm = 150.0f;
inline int FarOwned(const float* joints, uint32_t count, const int8_t* owner, const RigMap& rig, float reachCm,
                    int* worst, float* worstCm) {
    int beyond = 0;
    *worst = -1;
    *worstCm = 0.0f;
    for (uint32_t j = 0; j < count; ++j) {
        const int r = owner[j];
        if (r < 0 || r >= kRoles || rig.role[r] < 0) continue;
        const float* a = joints + static_cast<size_t>(j) * 16 + 12;
        const float* o = joints + static_cast<size_t>(rig.role[r]) * 16 + 12;
        const float dx = a[0] - o[0], dy = a[1] - o[1], dz = a[2] - o[2];
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!(d <= reachCm)) ++beyond;
        if (!(d <= *worstCm)) {
            *worstCm = d;
            *worst = static_cast<int>(j);
        }
    }
    return beyond;
}
// At most one owned joint in 50 may be that far (a prop on a long socket); more is a wrong tree.
inline bool OwnersReach(int beyond, uint32_t count) { return beyond * 50 <= static_cast<int>(count); }

// --- Plausible owners (2026-12-11 14:24) ------------------------------------------------------------
// The owner: "I also still saw meshes getting mangled". Every 653-joint corpse logged "the farthest
// 165 cm from its role's joint": a joint (a weapon, cloth or quiver socket) moved by a body part
// it does not sit on stretches the skin. So on the first pose, a joint over kPlausibleCm (x the
// rig's size: his pelvis-to-head against kPelvisHeadCm) from its owner's joint is re-owned to the
// role whose joint is nearest, if that one is within it, else left on the clip (-1). His joints
// named as Jin's root sockets stay on the clip. Role joints keep their roles.
inline constexpr float kPlausibleCm = 60.0f;
inline constexpr float kPelvisHeadCm = 65.0f;
struct Reowned {
    int reowned = 0, left = 0, rootLevel = 0;
    float scale = 1.0f;
};
inline Reowned ReownImplausible(const float* joints, uint32_t count, const RigMap& rig, const uint8_t* rootLevel,
                                int8_t* owner) {
    Reowned out;
    const auto at = [&](int j) { return joints + static_cast<size_t>(j) * 16 + 12; };
    const auto apart = [&](int a, int b) {
        const float* p = at(a);
        const float* q = at(b);
        const float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    const float ph = apart(rig.role[kPelvis], rig.role[kHead]);
    out.scale = std::isfinite(ph) ? Clamp(ph / kPelvisHeadCm, 0.8f, 1.3f) : 1.0f;
    const float most = kPlausibleCm * out.scale;
    bool isRole[kMostRigJoints] = {};
    for (int r = 0; r < kRoles; ++r) isRole[rig.role[r]] = true;
    for (uint32_t j = 0; j < count; ++j) {
        if (isRole[j]) continue;
        if (rootLevel && rootLevel[j]) {
            if (owner[j] >= 0) ++out.rootLevel;
            owner[j] = -1;
            continue;
        }
        const int r = owner[j];
        if (r < 0) continue;
        const float d = apart(static_cast<int>(j), rig.role[r]);
        if (d <= most) continue;
        int best = -1;
        float bestCm = most;
        for (int k = 0; k < kRoles; ++k) {
            const float dk = apart(static_cast<int>(j), rig.role[k]);
            if (dk <= bestCm) {
                bestCm = dk;
                best = k;
            }
        }
        owner[j] = static_cast<int8_t>(best);
        if (best >= 0) ++out.reowned;
        else ++out.left;
    }
    return out;
}

// --- Matrices (row-major 4x4, row vectors: rows X, Y, Z, place) ----------------------------------------

inline void BoneToRows(const Bone& b, float toUnits, float m[16]) {
    const Vec3 X = Rotate(b.q, V3(1, 0, 0)), Y = Rotate(b.q, V3(0, 1, 0)), Z = Rotate(b.q, V3(0, 0, 1));
    const float r[16] = {X.x, X.y, X.z, 0, Y.x, Y.y, Y.z, 0, Z.x, Z.y, Z.z, 0,
                         b.p.x * toUnits, b.p.y * toUnits, b.p.z * toUnits, 1};
    for (int i = 0; i < 16; ++i) m[i] = r[i];
}

// The inverse of an affine row-major 4x4 (any 3x3 part with a determinant). False when flat.
inline bool InverseAffine(const float m[16], float out[16]) {
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    const float det = a * A + b * B + c * C;
    if (!(std::fabs(det) > 1e-12f) || !std::isfinite(det)) return false;
    const float k = 1.0f / det;
    float r[16] = {A * k, -(b * i - c * h) * k, (b * f - c * e) * k, 0,
                   B * k, (a * i - c * g) * k, -(a * f - c * d) * k, 0,
                   C * k, -(a * h - b * g) * k, (a * e - b * d) * k, 0,
                   0, 0, 0, 1};
    const float tx = m[12], ty = m[13], tz = m[14];
    r[12] = -(tx * r[0] + ty * r[4] + tz * r[8]);
    r[13] = -(tx * r[1] + ty * r[5] + tz * r[9]);
    r[14] = -(tx * r[2] + ty * r[6] + tz * r[10]);
    for (int n = 0; n < 16; ++n) {
        if (!std::isfinite(r[n])) return false;
        out[n] = r[n];
    }
    return true;
}

inline bool IdentityRows(const float m[16], float tolerance) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (std::fabs(m[r * 4 + c] - (r == c ? 1.0f : 0.0f)) > tolerance) return false;
        }
    }
    return true;
}

// Each role's move in model space (the game's units), from `before` to `after` (world poses in
// metres; `toMetres` 0.01): delta = W x Old^-1 x New x W^-1. `have` gets a bit per role moved.
inline bool RoleDeltas(const Pose& before, const Pose& after, const float world[16], float toMetres,
                       float out[kRoles][16], uint32_t* have) {
    *have = 0;
    float worldInv[16];
    if (!(toMetres > 0.0f) || !InverseAffine(world, worldInv)) return false;
    const float units = 1.0f / toMetres;
    for (int r = 0; r < kRoles; ++r) {
        if (!((before.valid >> r) & 1u) || !((after.valid >> r) & 1u)) continue;
        float o[16], oInv[16], n[16], t1[16], t2[16], t3[16];
        BoneToRows(before.bone[r], units, o);
        BoneToRows(after.bone[r], units, n);
        if (!InverseAffine(o, oInv)) return false;
        MulRows(world, oInv, t1);
        MulRows(t1, n, t2);
        MulRows(t2, worldInv, t3);
        for (int i = 0; i < 16; ++i) {
            if (!std::isfinite(t3[i])) return false;
            out[r][i] = t3[i];
        }
        *have |= 1u << r;
    }
    return true;
}

// joints[j] = joints[j] x delta[owner[j]] for every owned joint whose owner moved. Returns how many.
inline int ApplyDeltas(float* joints, uint32_t count, const int8_t* owner, const float deltas[kRoles][16],
                       uint32_t have) {
    int n = 0;
    for (uint32_t j = 0; j < count; ++j) {
        const int r = owner[j];
        if (r < 0 || r >= kRoles || !((have >> r) & 1u)) continue;
        float* m = joints + static_cast<size_t>(j) * 16;
        float out[16];
        MulRows(m, deltas[r], out);
        for (int i = 0; i < 16; ++i) m[i] = out[i];
        ++n;
    }
    return n;
}

// Every joint finite and within `most` of `centre` (model space, the game's units).
inline bool SaneJoints(const float* joints, uint32_t count, const float centre[3], float most) {
    for (uint32_t j = 0; j < count; ++j) {
        const float* m = joints + static_cast<size_t>(j) * 16;
        for (int i = 0; i < 16; ++i) {
            if (!std::isfinite(m[i])) return false;
        }
        const float dx = m[12] - centre[0], dy = m[13] - centre[1], dz = m[14] - centre[2];
        if (dx * dx + dy * dy + dz * dz > most * most) return false;
    }
    return true;
}

// --- The world's clock ------------------------------------------------------------------------------

// From one pose job of the corpse to the next: the world's dt. Nothing across a stall (no job for
// `stall` s of wall time: a pause, a cutscene, the headset without focus) and nothing while the
// game's time scale is 0 (a menu) or unknown.
class Clock {
public:
    float Next(double wallNow, float timeScale, float stall) {
        const double last = last_;
        last_ = wallNow;
        if (last < 0.0) return 0.0f;
        const double gap = wallNow - last;
        if (!(gap > 0.0) || gap > stall) {
            ++stalls_;
            return 0.0f;
        }
        if (!std::isfinite(timeScale) || timeScale <= 0.0f) return 0.0f;
        const float scale = timeScale > 2.0f ? 2.0f : timeScale;
        return static_cast<float>(gap) * scale;
    }
    int stalls() const { return stalls_; }

private:
    double last_ = -1.0;
    int stalls_ = 0;
};

// --- The ground ---------------------------------------------------------------------------------------

// A 3x3 grid of ray hits around (cx, cy), `spacing` apart (cm; NAN where a ray met nothing), as a
// Field in metres. Holes take the middle of the hits; false when fewer than 3 hit.
inline constexpr float kGroundSpikeM = 0.4f;
inline bool FieldFromRays(const float* heights, float cx, float cy, float spacing, float toMetres,
                          Ground* out) {
    float sorted[9];
    int n = 0;
    for (int i = 0; i < 9; ++i) {
        if (std::isfinite(heights[i])) sorted[n++] = heights[i];
    }
    if (n < 3 || !(spacing > 0.0f) || !(toMetres > 0.0f)) return false;
    for (int i = 1; i < n; ++i) {
        for (int j = i; j > 0 && sorted[j] < sorted[j - 1]; --j) {
            const float t = sorted[j];
            sorted[j] = sorted[j - 1];
            sorted[j - 1] = t;
        }
    }
    const float middle = sorted[n / 2];
    // A hit over kGroundSpikeM above the middle is not his ground (another man's shoulder, a
    // crate, a branch): it is a hole. Such spikes made a ramp under the 2026-12-11 corpses.
    float kept[9];
    int good = 0;
    for (int i = 0; i < 9; ++i) {
        kept[i] = std::isfinite(heights[i]) && heights[i] * toMetres <= middle * toMetres + kGroundSpikeM ? heights[i] : NAN;
        good += std::isfinite(kept[i]) ? 1 : 0;
    }
    if (good < 3) return false;
    heights = kept;
    Ground g;
    g.kind = Ground::Kind::Field;
    g.nx = g.ny = 3;
    g.cell = spacing * toMetres;
    g.originX = (cx - spacing) * toMetres;
    g.originY = (cy - spacing) * toMetres;
    for (int i = 0; i < 9; ++i) g.height[i] = (std::isfinite(heights[i]) ? heights[i] : middle) * toMetres;
    *out = g;
    return true;
}

// --- Does the write stick? ----------------------------------------------------------------------------

// The camera update compares the palette's pelvis with the pelvis written at the hook (cm apart).
// After `kStickChecks` checks: stuck when most of them matched; otherwise the write is undone
// somewhere after the hook, and the body goes back to the game.
class StickCheck {
public:
    static constexpr int kStickChecks = 10;
    static constexpr float kStickCm = 3.0f;
    // A check; returns false once the write is known NOT to stick.
    bool Add(float apartCm) {
        if (!std::isfinite(apartCm)) return Ok();
        ++checks_;
        if (apartCm <= kStickCm) ++matched_;
        if (apartCm > most_) most_ = apartCm;
        return Ok();
    }
    bool Ok() const { return checks_ < kStickChecks || matched_ * 2 > checks_; }
    bool Known() const { return checks_ >= kStickChecks; }
    int checks() const { return checks_; }
    int matched() const { return matched_; }
    float most() const { return most_; }

private:
    int checks_ = 0, matched_ = 0;
    float most_ = 0.0f;
};

// --- The killing blow -----------------------------------------------------------------------------------

// The mod's killing hit (dismember::Blow's units: cm and cm/s) as the solver's: m and m/s.
struct Blow {
    bool known = false;
    Vec3 at, velocity;  // m, m/s
    float power = 1.0f;  // the hit's power x ragdoll.txt's `hit`
    Vec3 throwV;         // m/s: the whole body's push (ThrowOf), known blow or not
};
inline Blow BlowFrom(const float atCm[3], const float moveCmS[3], float power, float scale) {
    Blow b;
    const Vec3 at = V3(atCm[0], atCm[1], atCm[2]) * 0.01f;
    const Vec3 v = V3(moveCmS[0], moveCmS[1], moveCmS[2]) * 0.01f;
    if (!Finite(at) || !Finite(v) || !std::isfinite(power) || !std::isfinite(scale)) return b;
    b.known = true;
    b.at = at;
    b.velocity = v;
    b.power = (power > 0.0f ? power : 1.0f) * scale;
    return b;
}

// --- The death's throw (2026-12-11) ------------------------------------------------------------------
//
// The owner: "make the ragdoll a little more dramatic so that enemies get pushed around with a
// decent amount of force when they die." The killing blow alone (KillImpulse: 4 kg x 0.6 of the
// blade's speed, 30% to the whole body) moved an 85 kg body's pelvis 0.21 m/s for a 25 m/s cut,
// and the live swings are 10-14 m/s (lunge lines, 2026-12-11): a slump, not a throw. So the whole
// body also gets a speed of its own: kThrowPerHit m/s x the blow's speed against kThrowRefSpeed
// (held 0.6-1.5) x its power (which carries `hit`), at most kThrowMost, along the blow's way
// mixed half and half with the way from Jin to him, lifted by kThrowLift. A kill of the game's
// (no blow of the mod's known) gets kThrowGameKill x `hit` m/s from Jin. At `hit 2.5` a 10 m/s cut
// of power 1 throws him at 2.5 m/s (0.6 up): his pelvis ends 1.9 m away, 1.2 m with the blow alone
// (ragdoll_drive_selftest, the synthetic man on flat ground, gravity 13).
inline constexpr float kThrowPerHit = 0.8f;    // m/s
inline constexpr float kThrowRefSpeed = 8.0f;  // m/s of the blade or fist
inline constexpr float kThrowLeast = 0.6f, kThrowMore = 1.5f;
inline constexpr float kThrowLift = 0.25f;
inline constexpr float kThrowMost = 6.0f;      // m/s
inline constexpr float kThrowGameKill = 0.6f;  // m/s per `hit`
// `fromJin`: Jin to him (any length; 0 unknown), `hit`: ragdoll.txt's.
inline Vec3 ThrowOf(const Blow& b, Vec3 fromJin, float hit) {
    const Vec3 away = Finite(fromJin) ? Unit(V3(fromJin.x, fromJin.y, 0.0f), Vec3{}) : Vec3{};
    if (!std::isfinite(hit) || hit <= 0.0f) return Vec3{};
    float speed = 0.0f;
    Vec3 way = away;
    if (b.known && Finite(b.velocity) && std::isfinite(b.power) && b.power > 0.0f) {
        const float v = Length(b.velocity);
        speed = kThrowPerHit * Clamp(v / kThrowRefSpeed, kThrowLeast, kThrowMore) * b.power;
        const Vec3 along = Unit(V3(b.velocity.x, b.velocity.y, 0.0f), Vec3{});
        way = Unit(along + away, Length(along) > 0.0f ? along : away);
    } else {
        speed = kThrowGameKill * hit;
    }
    if (Length(way) < 0.5f) return Vec3{};
    speed = Clamp(speed, 0.0f, kThrowMost);
    return way * speed + V3(0.0f, 0.0f, kThrowLift * speed);
}

// --- The local frame ----------------------------------------------------------------------------------

// The probe of 2026-12-08 (four corpses, 817 lines): no simulated body ever slept, each wandered
// 80 to 270 m in 4 minutes and one rose 7 m. The solver works in float metres, and the bodies were
// near (-586, -5971, 28) m: a float's step there is 0.49 mm, while gravity moves a body 0.02 mm in
// one substep (8 substeps at 80 Hz). The velocities, (x - xPrev) / h, came out in steps of
// 0.35 m/s: noise that never settles. So the ragdoll is simulated around an anchor (the clip's
// pelvis at the start, in whole metres), and only its input and output are moved.
inline Vec3 AnchorOf(const Pose& p) {
    const Vec3 c = p.bone[kPelvis].p;
    if (!Finite(c)) return Vec3{};
    return V3(std::round(c.x), std::round(c.y), std::round(c.z));
}
inline void ShiftPose(Pose* p, Vec3 by) {
    for (int r = 0; r < kRoles; ++r) {
        if ((p->valid >> r) & 1u) p->bone[r].p = p->bone[r].p + by;
    }
}
// False for a callback ground (it cannot be moved): the caller keeps it world-placed.
inline bool ShiftGround(Ground* g, Vec3 by) {
    switch (g->kind) {
        case Ground::Kind::Plane: g->point = g->point + by; return true;
        case Ground::Kind::Field:
            g->originX += by.x;
            g->originY += by.y;
            for (int i = 0; i < g->nx * g->ny && i < Ground::kMost * Ground::kMost; ++i) g->height[i] += by.z;
            return true;
        case Ground::Kind::None: return true;
        default: return false;
    }
}

}  // namespace tsv::ragdoll
