#pragma once

// A man killed by the player's blade, sliced like bamboo until the game frees him (docs/MESH-SLICING.md stage R2,
// 2026-12-22): the rules that join the three tracks. Pure: no Windows, D3D or game code (slice_kill_selftest).
//
//   BodyPieces.h   (physics)   one body per joint group, a stroke read into a cut, the pieces' motion
//   MeshCut.h      (geometry)  a skinned body cut by a plane in the pose it has, the cut faces filled
//   SlicePieces.h  (drawing)   the game's own meshes with every piece in them, each on its own rows
//
// The physics decides. A stroke cuts BodyPieces first, at once, and leaves a record: the plane, his pose then, and
// which new piece has the skin of each role on each side. The worker cuts his meshes by the records it has not done
// yet, each in ITS pose, so no stroke is lost while a cut is being made. Then the draw shows the new pieces.
//
//   Words      slice.txt's `kill` and what may follow it
//   RoleRig    every joint of his skin: the role (of 17) it goes with, and where it sits under it
//   Frames     the pieces' poses, from the pose job to the game's bone worker, without a lock
//   Cutter     the records into slicedraw::CutMesh, one meshcut::Body for each detail class
//   Field      the ground's rays into a height field
//   Images     the blades' last images, for a stroke that began before its body was opened

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/BodyPieces.h"
#include "game/MeshCut.h"
#include "game/RagdollAlive.h"
#include "game/RagdollRig.h"
#include "game/SliceDraw.h"
#include "game/SliceGore.h"
#include "render/SliceCut.h"

namespace tsv::slicekill {

namespace alive = ragdoll::alive;
using ragdoll::Bone;
using ragdoll::kRoles;
using ragdoll::Pose;
using ragdoll::Vec3;

// --- slice.txt `kill` ----------------------------------------------------------------------------------

inline constexpr int kMostBodies = 4;                        // men who take cuts at once: each holds his meshes in CPU memory
inline constexpr int kMostInPieces = slicedraw::kMostDrawn;  // and with those who settled

struct Words {
    bool there = false;       // the word `kill` is in the file
    bool on = false;          // and not `kill off`
    int bodies = kMostBodies; // men who take cuts at once
    float thrown = 0.33f;     // a man the killing stroke cuts keeps this share of the death's throw
    bool through = true;      // a firm killing stroke goes all the way through him (Through below)
    float firm = 6.0f;        // m/s: how fast it must be for that
    bool blood = true;        // the game's blood at each cut
    bool flesh = true;        // the cut faces are his own gore (with the game's Blood option on)
    bool gravitySet = false;  // else ragdoll.txt's
    pieces::Tuning tuning;
    char unknown[48] = "";    // the first word not understood
};
inline Words ParseWords(const std::string& text) {
    Words w;
    const std::vector<std::string> words = slice::detail::Words(text);
    size_t i = 0;
    while (i < words.size() && words[i] != "kill") {
        if (words[i] == "halves") return w;  // the bare draw proof (SliceDraw.h)
        ++i;
    }
    if (i == words.size()) return w;
    w.there = w.on = true;
    for (++i; i < words.size(); ++i) {
        const std::string& word = words[i];
        const std::string next = i + 1 < words.size() ? words[i + 1] : std::string();
        float v = 0.0f;
        const bool number = slice::detail::Number(next, &v);
        if (word == "off" || word == "on") {
            w.on = word == "on";
        } else if (word == "blood" && (next == "on" || next == "off")) {
            w.blood = next == "on";
            ++i;
        } else if (word == "through" && (next == "on" || next == "off")) {
            w.through = next == "on";
            ++i;
        } else if (word == "firm" && number) {
            w.firm = std::clamp(v, 0.0f, 40.0f);
            ++i;
        } else if (word == "flesh" && (next == "on" || next == "off")) {
            w.flesh = next == "on";
            ++i;
        } else if (word == "bodies" && number) {
            w.bodies = static_cast<int>(std::clamp(v, 1.0f, static_cast<float>(kMostBodies)));
            ++i;
        } else if (word == "thrown" && number) {
            w.thrown = std::clamp(v, 0.0f, 1.0f);
            ++i;
        } else {
            const pieces::TuningRow* row = nullptr;
            for (const pieces::TuningRow& r : pieces::kTuningRows) {
                if (number && word == r.name) row = &r;
            }
            if (!row) {
                if (!w.unknown[0]) std::snprintf(w.unknown, sizeof(w.unknown), "%s", word.c_str());
                continue;
            }
            w.tuning.*(row->value) = v;
            w.gravitySet = w.gravitySet || row->value == &pieces::Tuning::gravity;
            ++i;
        }
    }
    pieces::Bound(&w.tuning);
    return w;
}

// --- Room ------------------------------------------------------------------------------------------------
//
// Four men take cuts at once. A body in pieces is never handed back whole while there is another way, and the game
// keeps it for long, so a new kill makes one SETTLE: it lies in its pieces, drawn, takes no more cuts and gives its
// meshes' memory back. Eight in all; past that the settled one the player sees least is let go.

struct Seat {
    bool used = false;
    bool cut = false;      // in pieces (else open, and no stroke has gone through him yet)
    bool settled = false;
    bool asleep = false;   // every piece lies still
    bool idle = false;     // no cut of his is on its way: he can settle now
    bool behind = false;   // the player looks the other way
    double start = 0.0;    // his death
    double lastCut = 0.0;
    double quiet = 0.0;    // s since then
    float distance = NAN;  // cm from the camera; NAN: not known, taken as near
};
enum class Do : uint8_t { Open, Settle, GiveUp, LetGo, Wait };
struct Move {
    Do what = Do::Wait;
    int who = -1;  // Wait: the one longest without a cut (-1: none is in pieces)
};
inline constexpr float kNearCm = 1000.0f;
inline constexpr double kQuietS = 2.0;  // one still moving, but cut no more for this long, makes room too
// What makes room for one more man, one thing at a time: ask again after each until Open or Wait.
inline Move MakeRoom(const Seat* s, int n, int mostOpen, int mostAll) {
    int open = 0, all = 0;
    for (int i = 0; i < n; ++i) {
        all += s[i].used ? 1 : 0;
        open += s[i].used && !s[i].settled ? 1 : 0;
    }
    if (open >= mostOpen) {
        int still = -1, quiet = -1, whole = -1, longest = -1;
        for (int i = 0; i < n; ++i) {
            if (!s[i].used || s[i].settled) continue;
            if (!s[i].cut) {
                if (whole < 0 || s[i].start < s[whole].start) whole = i;
                continue;
            }
            if (s[i].asleep && s[i].idle && (still < 0 || s[i].start < s[still].start)) still = i;
            if (s[i].quiet >= kQuietS && s[i].idle && (quiet < 0 || s[i].lastCut < s[quiet].lastCut)) quiet = i;
            if (longest < 0 || s[i].lastCut < s[longest].lastCut) longest = i;
        }
        if (still >= 0) return {Do::Settle, still};
        if (quiet >= 0) return {Do::Settle, quiet};  // (he moves on: only his meshes and the cutter are given back)
        if (whole >= 0) return {Do::GiveUp, whole};  // nobody has cut him: he is an ordinary corpse again
        return {Do::Wait, longest};
    }
    if (all < mostAll) return {Do::Open, -1};
    int best = -1;
    const auto near_ = [&](int i) { return !(s[i].distance > kNearCm); };
    for (int i = 0; i < n; ++i) {
        if (!s[i].used || !s[i].settled) continue;
        if (best < 0) {
            best = i;
        } else if (near_(i) != near_(best)) {
            if (!near_(i)) best = i;
        } else if (s[i].behind != s[best].behind) {
            if (s[i].behind) best = i;
        } else if (s[i].distance > s[best].distance) {
            best = i;
        }
    }
    return best >= 0 ? Move{Do::LetGo, best} : Move{Do::Wait, -1};
}
inline constexpr double kWaitForRoomS = 10.0;  // a kill waits this long for a body to come to rest

// A man's place in the pool: his again only when he was let go AND nothing holds him (SliceDraw.h Hold). A job that
// copies his meshes may take longer than any time one would wait.
class Place {
public:
    std::atomic<int> holds{0};
    bool Free() const { return !used_; }
    bool In() const { return used_ && !ended_; }
    void Take() {
        used_ = true;
        ended_ = false;
    }
    bool End() {  // false: he was let go already
        if (!In()) return false;
        return ended_ = true;
    }
    bool Sweep() {  // true once: nobody can read him any more
        if (!used_ || !ended_ || holds.load(std::memory_order_acquire) != 0) return false;
        used_ = false;
        return true;
    }

private:
    bool used_ = false, ended_ = false;  // the camera's
};

// --- Rows (three of four floats: posed_i = row_i.xyz . bind + row_i.w) -----------------------------------

inline bool InverseRow(const float r[12], float out[12]) {
    const double a = r[0], b = r[1], c = r[2], d = r[4], e = r[5], f = r[6], g = r[8], h = r[9], k = r[10];
    const double det = a * (e * k - f * h) - b * (d * k - f * g) + c * (d * h - e * g);
    if (!std::isfinite(det) || std::fabs(det) < 1e-9) return false;
    const double inv[9] = {(e * k - f * h) / det, (c * h - b * k) / det, (b * f - c * e) / det,
                           (f * g - d * k) / det, (a * k - c * g) / det, (c * d - a * f) / det,
                           (d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) out[i * 4 + j] = static_cast<float>(inv[i * 3 + j]);
        out[i * 4 + 3] = static_cast<float>(-(inv[i * 3] * r[3] + inv[i * 3 + 1] * r[7] + inv[i * 3 + 2] * r[11]));
    }
    return true;
}
inline Vec3 PlaceOf(const float r[12], const float p[3]) {
    return ragdoll::V3(r[0] * p[0] + r[1] * p[1] + r[2] * p[2] + r[3], r[4] * p[0] + r[5] * p[1] + r[6] * p[2] + r[7],
                       r[8] * p[0] + r[9] * p[1] + r[10] * p[2] + r[11]);
}

// His skin's joints under the 17 roles, from one frame of his: `rows` (each joint's world matrix x its inverse
// bind, absolute cm: the palette the game draws him with) and `binds` (the inverse binds, cm). A joint's own world is
// row x bind, so the roles' places come out of the very rows he is drawn by, whatever frame they are of.
struct RoleRig {
    int joints = 0;
    std::vector<int8_t> role;   // by joint
    std::vector<uint8_t> own;   // by joint: 0 = no role had it, it goes as its role's own joint does
    std::vector<float> under;   // by joint, 12 floats: its row as seen from its role's joint, cm
    int16_t joint[kRoles] = {};
    float bind[kRoles][12] = {};  // the role joints' bind matrices, cm
    float place[kRoles][3] = {};  // and places
    Pose rest;                    // the roles in the frame it was captured from, world m
    int adopted = 0;              // joints no role had: given to the nearest

    bool Make(const float* rows, const float* binds, int count, const int8_t* owner, const int16_t roleJoint[kRoles],
              const char** why) {
        joints = 0;
        adopted = 0;
        for (int k = 0; k < kRoles; ++k) {
            const int j = roleJoint[k];
            if (j < 0 || j >= count) return (*why = "a role has no joint in his skin", false);
            joint[k] = static_cast<int16_t>(j);
            if (!InverseRow(binds + static_cast<size_t>(j) * 12, bind[k])) return (*why = "an inverse bind is not one", false);
            for (int i = 0; i < 3; ++i) place[k][i] = bind[k][i * 4 + 3];
        }
        role.assign(static_cast<size_t>(count), 0);
        own.assign(static_cast<size_t>(count), 1);
        under.assign(static_cast<size_t>(count) * 12, 0.0f);
        for (int j = 0; j < count; ++j) {
            int k = owner[j];
            if (k < 0 || k >= kRoles) {
                float m[12];
                k = 0;
                if (InverseRow(binds + static_cast<size_t>(j) * 12, m)) {
                    float best = 1e30f;
                    for (int q = 0; q < kRoles; ++q) {  // in the bind pose: the clip may have it anywhere
                        float d = 0.0f;
                        for (int i = 0; i < 3; ++i) d += (m[i * 4 + 3] - place[q][i]) * (m[i * 4 + 3] - place[q][i]);
                        if (d < best) best = d, k = q;
                    }
                }
                own[static_cast<size_t>(j)] = 0;
                ++adopted;
            }
            role[static_cast<size_t>(j)] = static_cast<int8_t>(k);
        }
        joints = count;
        if (!Capture(rows, why)) return (joints = 0, false);
        *why = "";
        return true;
    }
    // Every joint under its role as `rows` (his, cm) have it. False: nothing is changed.
    bool Capture(const float* rows, const char** why) {
        Pose now;
        for (int k = 0; k < kRoles; ++k) {
            const float* r = rows + static_cast<size_t>(joint[k]) * 12;
            float m[16] = {};
            for (int c = 0; c < 3; ++c) {
                for (int i = 0; i < 3; ++i) m[c * 4 + i] = r[i * 4] * bind[k][c] + r[i * 4 + 1] * bind[k][4 + c] + r[i * 4 + 2] * bind[k][8 + c];
            }
            const Vec3 at = PlaceOf(r, place[k]);
            m[12] = at.x;
            m[13] = at.y;
            m[14] = at.z;
            m[15] = 1.0f;
            if (!ragdoll::BoneFromRows(m, 0.01f, &now.bone[k])) return (*why = "a role's matrix is not a pose", false);
            now.valid |= 1u << k;
        }
        for (int i = 0; i < joints * 12; ++i) {
            if (!std::isfinite(rows[i])) return (*why = "a row of his is not finite", false);
        }
        rest = now;
        for (int j = 0; j < joints; ++j) {
            const int k = role[static_cast<size_t>(j)];
            const float* r = rows + static_cast<size_t>(own[static_cast<size_t>(j)] ? j : joint[k]) * 12;
            const Bone& b = rest.bone[k];
            float* u = &under[static_cast<size_t>(j) * 12];
            for (int c = 0; c < 4; ++c) {
                Vec3 v = ragdoll::V3(r[c], r[4 + c], r[8 + c]);
                if (c == 3) v = v - b.p * 100.0f;
                v = ragdoll::Unrotate(b.q, v);
                u[c] = v.x;
                u[4 + c] = v.y;
                u[8 + c] = v.z;
            }
        }
        return true;
    }
    // Joint j's row with its role at `b` (m): the place comes out in m x `scale`.
    void Row(int j, const Bone& b, float scale, float out[12]) const {
        const float* u = &under[static_cast<size_t>(j) * 12];
        for (int c = 0; c < 4; ++c) {
            Vec3 v = ragdoll::Rotate(b.q, ragdoll::V3(u[c], u[4 + c], u[8 + c]));
            if (c == 3) v = b.p * scale + v * (scale * 0.01f);
            out[c] = v.x;
            out[4 + c] = v.y;
            out[8 + c] = v.z;
        }
    }
};

// --- The stroke that killed him ----------------------------------------------------------------------------
//
// It is felt as going through him, and RealHit has it as a cut; but the blade is stopped by nothing, and in the hand it is
// often short of the far side or already past when his ragdoll begins (bout 410 and 2026-12-28: 4 of 7 killing strokes went
// 0 to 51% of the way and left him whole). So a firm one is carried through: the plane of the blade and its motion, where
// it met him, through the part of him it met.

struct KillBlow {
    bool known = false;   // the player's own blade; else nothing is carried through (an arrow, a fire, a fall, a finisher)
    bool thrust = false;
    bool boss = false;    // a duel's end is a scene of the game's
    bool parted = false;  // it took his head or a limb
    int blade = 0;        // 1: the tanto
    Vec3 at, line, move;  // world m: where it met him, hilt to tip, its motion there (m/s)
};
enum class Firm : uint8_t { Yes, Off, Unknown, Boss, Parted, Thrust, Slow, Along };
inline const char* FirmName(Firm f) {
    static const char* const n[] = {"firm", "`through off`", "no blow of the player's blade is known", "a duelist or a boss", "it took his head or a limb",
                                    "a thrust", "too slow", "the blade went along itself: a poke or a draw cut"};
    return n[static_cast<int>(f)];
}
// Whether it goes through him, and the plane's normal (1 long).
inline Firm IsFirm(const KillBlow& b, bool on, float speed, Vec3* normal) {
    if (!on) return Firm::Off;
    if (!b.known || !ragdoll::Finite(b.at) || !ragdoll::Finite(b.line) || !ragdoll::Finite(b.move) || !(ragdoll::Length(b.line) > 0.05f)) return Firm::Unknown;
    if (b.boss) return Firm::Boss;
    if (b.parted) return Firm::Parted;
    if (b.thrust) return Firm::Thrust;
    const Vec3 across = ragdoll::Cross(ragdoll::Unit(b.line, ragdoll::V3(0, 0, 1)), b.move);  // the motion's share across the blade
    if (!(ragdoll::Length(b.move) >= speed)) return Firm::Slow;
    if (!(ragdoll::Length(across) >= 0.5f * ragdoll::Length(b.move))) return Firm::Along;
    *normal = ragdoll::Unit(across, ragdoll::V3(0, 0, 1));
    return Firm::Yes;
}
// `anchor`: world m of the body's own origin. Nothing when his own stroke has cut what it met. True: `out` is the cut.
inline bool CarryThrough(pieces::Sliced* body, const KillBlow& b, Vec3 normal, Vec3 anchor, uint32_t stroke, double now, pieces::Verdict* out) {
    const Vec3 at = b.at - anchor;
    int nearest = -1;
    float best = 1e30f;
    for (int i = 0; i < pieces::kMostCells; ++i) {
        Vec3 a, z, va, vz;
        float radius = 0.0f, s = 0.0f, t = 0.0f;
        if (!body->cell(i).used || !body->Capsule(i, &a, &z, &radius, &va, &vz)) continue;
        ragdoll::ClosestSegments(at, at, a, z, &s, &t);
        const float d = ragdoll::Length(a + (z - a) * t - at) - radius;
        if (d < best) best = d, nearest = i;
    }
    if (nearest < 0) return false;
    // His own stroke went through that limb there already.
    const auto limbOf = [](int role) {
        return role <= ragdoll::kHead ? 0 : role <= ragdoll::kHandL ? 1 : role <= ragdoll::kHandR ? 2 : role <= ragdoll::kFootL ? 3 : 4;
    };
    const int limb = limbOf(ragdoll::kBodyDefs[body->cell(nearest).body].joint);
    for (int i = 0; i < body->Records(); ++i) {
        const pieces::CutRecord& r = body->record(i);
        bool same = false;
        for (int role = 0; role < kRoles; ++role) same = same || (((r.cutRoles >> role) & 1u) && limbOf(role) == limb);
        if (same && std::fabs(ragdoll::Dot(at - r.point, r.normal)) < 0.2f) return false;
    }
    const int slot = body->cell(nearest).piece;
    const auto& r = body->rigid(body->cell(nearest).rigid);
    const float off = ragdoll::Dot(r.x + ragdoll::Rotate(r.q, body->cell(nearest).centre) - at, normal);
    // Where it met him; or a little nearer the middle of that limb, when only a shaving would come off there.
    for (const float in : {0.0f, 0.3f, 0.6f, 1.0f}) {
        pieces::CutOrder o;
        float area = 0.0f;
        o.piece = body->at(slot).id;
        o.point = at + normal * (off * in);
        o.normal = normal;
        o.way = ragdoll::Unit(ragdoll::Flatten(b.move, normal), ragdoll::Perpendicular(normal));
        o.speed = ragdoll::Length(b.move);
        o.blade = b.blade;
        o.stroke = stroke;
        o.now = now;
        if (!body->Through(slot, o.point, normal, o.cells, &area) || !((o.cells[nearest >> 6] >> (nearest & 63)) & 1u)) continue;
        const pieces::CutResult cut = body->Cut(o);
        if (cut.why != pieces::Why::Cut) continue;
        *out = pieces::Verdict{};
        out->why = cut.why;
        out->piece = o.piece;
        out->cover = 1.0f;
        out->speed = o.speed;
        out->at = o.point;
        out->way = o.way;
        out->result = cut;
        return true;
    }
    return false;
}

// --- The pieces' poses, to the bone worker ---------------------------------------------------------------

// Which piece each was cut from. Only grows; a reader sees whole entries.
class Lineage {
public:
    static constexpr int kMost = 256;
    void Clear() { count_.store(0, std::memory_order_release); }
    void Add(uint32_t id, uint32_t parent) {
        const int n = count_.load(std::memory_order_relaxed);
        if (n >= kMost) return;
        e_[n] = {id, parent};
        count_.store(n + 1, std::memory_order_release);
    }
    bool Parent(uint32_t id, uint32_t* parent) const {
        const int n = count_.load(std::memory_order_acquire);
        for (int i = 0; i < n; ++i) {
            if (e_[i].id == id) return (*parent = e_[i].parent, true);
        }
        return false;
    }
    bool Under(uint32_t id, uint32_t from) const {
        for (int k = 0; k < kMost; ++k) {
            if (id == from) return true;
            if (!Parent(id, &id)) return false;
        }
        return false;
    }

private:
    struct Entry {
        uint32_t id = 0, parent = 0;
    } e_[kMost];
    std::atomic<int> count_{0};
};

// One pose job's result.
struct Frame {
    struct One {
        uint32_t id = 0, own = 0;  // the roles it has flesh of
        float mass = 0.0f;
        Pose pose;                 // world m
    };
    int count = 0;
    One piece[pieces::kMostPieces];
    Pose drawn;  // his skeleton as this job wrote it, world m: which frame a palette is of

    const One* Find(uint32_t id) const {
        for (int i = 0; i < count; ++i) {
            if (piece[i].id == id) return &piece[i];
        }
        return nullptr;
    }
    // The roles of everything that came from `from` (0: all of him): each from the piece that has it, the heaviest
    // first. `rigid`: all of them from the heaviest piece. False when none of it is here.
    bool Gather(const Lineage& line, uint32_t from, bool rigid, Pose* out) const {
        const One *best[kRoles] = {}, *heavy = nullptr;
        for (int i = 0; i < count; ++i) {
            const One& p = piece[i];
            if (from && !line.Under(p.id, from)) continue;
            if (!heavy || p.mass > heavy->mass) heavy = &p;
            for (int k = 0; k < kRoles; ++k) {
                if (((p.own >> k) & 1u) && (!best[k] || p.mass > best[k]->mass)) best[k] = &p;
            }
        }
        if (!heavy) return false;
        for (int k = 0; k < kRoles; ++k) out->bone[k] = (best[k] && !rigid ? best[k] : heavy)->pose.bone[k];
        out->valid = heavy->pose.valid;
        return true;
    }
};

class Frames {
public:
    static constexpr int kKept = 4;
    void Clear() {
        for (auto& s : seq_) s.store(0, std::memory_order_release);
        count_ = 0;
    }
    // One writer at a time (the slot's lock).
    Frame& Begin() {
        at_ = static_cast<int>(count_ % kKept);
        seq_[at_].store(0, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        return frame_[at_];
    }
    Frame& Current() { return frame_[at_]; }  // between Begin and End
    void End() {
        ++count_;
        seq_[at_].store(count_, std::memory_order_release);
        newest_.store(count_, std::memory_order_release);
    }
    // The frame whose skeleton is nearest his roles as drawn (`at`: cm, world), the newest of equals. `most`: over
    // this (cm, a role's mean) none is his, and the newest is taken: his skeleton was not written that frame.
    // Returns its number, 0 for none.
    uint32_t Pick(const Vec3 at[kRoles], float most, const Frame** out) const {
        static constexpr int kLook[] = {ragdoll::kPelvis, ragdoll::kHead, ragdoll::kHandL, ragdoll::kHandR, ragdoll::kFootL, ragdoll::kFootR};
        uint32_t best = 0, last = 0;
        float bestOff = 1e30f;
        for (int i = 0; i < kKept; ++i) {
            const uint32_t s = seq_[i].load(std::memory_order_acquire);
            if (!s) continue;
            float off = 0.0f;
            for (const int k : kLook) off += ragdoll::Length(frame_[i].drawn.bone[k].p * 100.0f - at[k]) / 6.0f;
            last = std::max(last, s);
            if (!(off <= most) || off > bestOff + 0.05f || (off > bestOff - 0.05f && s < best)) continue;
            best = s;
            bestOff = std::min(bestOff, off);
        }
        if (!best) best = last;
        *out = best ? &frame_[(best - 1) % kKept] : nullptr;
        return best;
    }
    bool Still(uint32_t number) const {
        std::atomic_thread_fence(std::memory_order_acquire);
        return number && seq_[(number - 1) % kKept].load(std::memory_order_relaxed) == number;
    }

private:
    Frame frame_[kKept];
    std::atomic<uint32_t> seq_[kKept] = {};  // the frame's number; 0: being written
    std::atomic<uint32_t> newest_{0};
    uint32_t count_ = 0;
    int at_ = 0;
};

// What slicedraw's PoseFn does. `rig` is the bone worker's from the first cut on: it takes every joint (a finger, a
// robe's hem) as it is in the frame the cut comes on, so nothing of him jumps then.
struct Posing {
    RoleRig rig;
    Frames frames;
    Lineage line;
    std::atomic<bool> shown{false};  // the first cut is on the screen
    std::atomic<bool> stuck{false};  // a later cut could not be made: what it was to divide moves as one
};
inline bool PieceRows(Posing* p, uint32_t piece, const uint16_t* joint, int n, const float* his, int hisJoints, float* out) {
    if (p->rig.joints <= 0 || hisJoints < p->rig.joints) return false;
    if (!p->shown.load(std::memory_order_relaxed)) {
        const char* why = "";
        p->rig.Capture(his, &why);
    }
    Vec3 at[kRoles];
    for (int k = 0; k < kRoles; ++k) at[k] = PlaceOf(his + static_cast<size_t>(p->rig.joint[k]) * 12, p->rig.place[k]);
    for (int tries = 0; tries < 3; ++tries) {
        const Frame* f = nullptr;
        const uint32_t number = p->frames.Pick(at, 5.0f, &f);
        if (!number) return false;
        Pose pose;
        bool ok = false;
        // Itself; or what it was cut into since (its own mesh is still drawn); or, in an older frame, what it was cut from.
        uint32_t id = piece;
        for (int up = 0; up < Lineage::kMost && !ok; ++up) {
            if (const Frame::One* one = f->Find(id)) {
                pose = one->pose;
                ok = true;
            } else {
                ok = f->Gather(p->line, id, p->stuck.load(std::memory_order_relaxed), &pose);
            }
            if (!ok && !p->line.Parent(id, &id)) break;
        }
        if (ok) {
            for (int i = 0; i < n; ++i) {
                if (joint[i] >= p->rig.joints) return false;
                p->rig.Row(joint[i], pose.bone[p->rig.role[joint[i]]], 100.0f, out + static_cast<size_t>(i) * 12);
            }
        }
        if (p->frames.Still(number)) {
            if (ok) p->shown.store(true, std::memory_order_release);
            return ok;
        }
    }
    return false;
}

// The pieces of `b` into a frame (`shift`: its place in the world, m). `drawn` over them all while he is held together.
inline void Publish(const pieces::Sliced& b, Vec3 shift, const Pose& drawn, const Pose* anim, float weight, bool together,
                    Frame* f) {
    f->count = 0;
    f->drawn = drawn;
    for (int i = 0; i < pieces::kMostPieces; ++i) {
        const pieces::Sliced::Piece& p = b.at(i);
        if (!p.used) continue;
        Frame::One& o = f->piece[f->count++];
        o.id = p.id;
        o.mass = p.mass;
        o.own = 0;
        for (int k = 0; k < kRoles; ++k) o.own |= p.role[k].own ? 1u << k : 0u;
        if (together) {
            o.pose = drawn;
            continue;
        }
        b.GetPose(p.id, &o.pose);
        for (Bone& bone : o.pose.bone) bone.p = bone.p + shift;
        if (anim && weight < 1.0f) {  // the ragdoll still comes in from the clip (ragdoll.txt `blend`)
            Pose mixed;
            ragdoll::BlendPose(*anim, o.pose, weight, &mixed);
            o.pose = mixed;
        }
    }
}

// --- The small pieces, underfoot ---------------------------------------------------------------------------
//
// The ragdoll's touch pass knows each limb's heaviest solid only (12 a body). What was cut off beside those (a hand, half
// a shin, a slice of the trunk) is met here, by the same rules: a foot or a hand carries it along, a blade drags it.

struct Toucher {  // the player's foot, hand or blade, world m
    bool ok = false;
    alive::By kind = alive::By::Foot;
    alive::Shape shape, back;  // now, and half an image ago (a fast blade)
};
// `heavy`: the solids the touch pass has already (-1: none). Returns the pieces pushed.
inline int Nudge(pieces::Sliced* b, const int heavy[ragdoll::kBodies], const Toucher* by, int n, Vec3 anchor, float push) {
    if (!b->sliced() || !(push > 0.0f)) return 0;
    int pushed = 0;
    for (int i = 0; i < pieces::kMostCells; ++i) {
        const auto& c = b->cell(i);
        if (!c.used || c.piece < 0 || std::find(heavy, heavy + ragdoll::kBodies, i) != heavy + ragdoll::kBodies) continue;
        alive::Shape s;
        if (!b->Capsule(i, &s.a, &s.b, &s.radius, &s.va, &s.vb)) continue;
        s.a = s.a + anchor;
        s.b = s.b + anchor;
        for (int k = 0; k < n; ++k) {
            if (!by[k].ok) continue;
            alive::Contact ct = alive::Meet(by[k].shape, s);
            if (!ct.met && by[k].kind == alive::By::Blade) ct = alive::Meet(by[k].back, s);
            if (!ct.met) continue;
            const Vec3 j = alive::PushOf(by[k].kind, ct, c.mass, push);
            const auto& p = b->at(c.piece);
            if (alive::Takes(p.asleep, j, c.mass) && b->Push(p.id, ct.at - anchor, j)) ++pushed;
        }
    }
    return pushed;
}

// --- Before he dies -----------------------------------------------------------------------------------------
//
// Copying and preparing his meshes takes 0.1 to 0.7 s on the worker: too long after a blow that should have gone through
// him. So one the player's blade comes at, or has hurt, is made ready while he lives (slicedraw::Ready).

// The blade between two images comes at a man who stands at `feet` (world m).
inline bool ComesAt(const pieces::BladeImage& was, const pieces::BladeImage& now, Vec3 feet) {
    const float dt = static_cast<float>(now.t - was.t);
    if (!was.ok || !now.ok || !(dt > 1.0e-4f) || dt > 0.1f || !ragdoll::Finite(feet)) return false;
    if (!(ragdoll::Length(now.tip - was.tip) >= 3.0f * dt)) return false;  // m/s: a swing, not a guard held up
    const auto off = [&](const pieces::BladeImage& b) {
        float s = 0.0f, t = 0.0f;
        const Vec3 head = feet + ragdoll::V3(0, 0, 1.8f);
        ragdoll::ClosestSegments(b.hilt, b.tip, feet, head, &s, &t);
        return ragdoll::Length(b.hilt + (b.tip - b.hilt) * s - feet - (head - feet) * t);
    };
    const float d = off(now);
    return d < 0.6f || (d < 1.4f && d < off(was));
}

// --- His meshes, cut -------------------------------------------------------------------------------------

struct Order {
    uint32_t cut = 0, parent = 0;
    Vec3 point, normal;  // where BodyPieces had him: metres, near the origin
    uint32_t pieceOf[2][kRoles] = {};
    Pose pose;
};
inline Order OrderOf(const pieces::CutRecord& r) {
    Order o;
    o.cut = r.id;
    o.parent = r.parent;
    o.point = r.point;
    o.normal = r.normal;
    std::memcpy(o.pieceOf, r.pieceOf, sizeof(o.pieceOf));
    o.pose = r.pose;
    return o;
}

struct Report {
    int fates[meshcut::kFates] = {};  // of the finest class's lines
    int classes = 0, divided = 0;     // detail classes his piece was in, and those the plane divided
    int byRole = 0;                   // pieces taken out by their roles alone, no clean face
    int capTriangles = 0;
    float capArea = 0.0f;             // m2, the finest class's
    float open = 0.0f;                // m of its lines that nothing closes
    const char* refused = nullptr;    // why the plane did not divide a class
    int Closed() const {
        using meshcut::Fate;
        return fates[static_cast<int>(Fate::Capped)] + fates[static_cast<int>(Fate::CappedGap)] + fates[static_cast<int>(Fate::Covered)];
    }
    int Open() const {
        using meshcut::Fate;
        return fates[static_cast<int>(Fate::LeftOpen)] + fates[static_cast<int>(Fate::InsideOut)] + fates[static_cast<int>(Fate::Failed)];
    }
    void Print(uint32_t cut, char* out, size_t size) const {
        using meshcut::Fate;
        std::snprintf(out, size,
                      "cut %u: %d lines closed (%d of them under %d face(s) over all of him), %d LEFT OPEN (%.0f cm: loose cloth, hair), "
                      "%d round a sleeve, %d too small; %.0f cm2 of face; %d of %d detail classes divided%s%s%s",
                      cut, Closed(), fates[static_cast<int>(Fate::Covered)], fates[static_cast<int>(Fate::Core)], Open(), open * 100.0f,
                      fates[static_cast<int>(Fate::Wrapper)], fates[static_cast<int>(Fate::TooSmall)], capArea * 1.0e4f, divided,
                      classes, byRole ? ", a piece torn out by its joints" : "", refused ? ": " : "", refused ? refused : "");
    }
};

// The worker's own. A part: one of slicedraw::Body's; a class: all parts of one detail class.
class Cutter {
public:
    static constexpr int kRowsSafe = 3200;         // of the palette's 4,096: past it no more cuts
    static constexpr uint32_t kVerticesSafe = 56000;  // of a part's 65,535
    bool (*cancelled)(void*) = nullptr;
    void* cancelledArg = nullptr;
    meshcut::Scratch* scratch = nullptr;  // the worker's one for all men, set before Build; null: its own
    bool gore = false;  // his gore part is shown (slicedraw::Body::gore): Emit draws the flesh of his faces with it

    bool built() const { return !classes_.empty(); }
    bool full() const { return full_; }
    int classes() const { return static_cast<int>(classes_.size()); }
    // `added`: a vertex of that part's CutMesh; one of a cut face, not of his skin (the tests).
    bool IsFace(int part, uint32_t added) const {
        for (const Class& c : classes_) {
            if (c.gorePart == part) return true;
            for (size_t i = 0; i < c.part.size(); ++i) {
                if (c.part[i] == part) return added >= c.body.meshes[i].Vertices() - c.body.meshes[i].sourceVertices;
            }
        }
        return false;
    }
    // The memory it has taken, without a shared scratch's.
    size_t Bytes() const {
        size_t n = meshcut::Held(classes_) + own_.Bytes();
        for (const Class& c : classes_) n += meshcut::Held(c.part) + meshcut::Held(c.body) + meshcut::Held(c.capPart) + meshcut::Held(c.capFrom);
        return n;
    }

    // One made before he died (slicedraw::Ready), now his: his whole body is `whole`, and what he no longer shows
    // (body.part under 0) is taken out of it.
    void Adopt(const slicedraw::Body& b, uint32_t whole) {
        options_.cancelled = cancelled;
        options_.cancelledArg = cancelledArg;
        for (Class& c : classes_) {
            c.pid.clear();
            for (meshcut::Piece& p : c.body.pieces) {
                c.pid[p.id] = whole;
                std::vector<uint32_t> index;
                std::vector<meshcut::Range> ranges;
                bool gone = false;
                for (const meshcut::Range& r : p.ranges) gone = gone || b.part[static_cast<size_t>(c.part[r.mesh])] < 0;
                if (!gone) continue;
                for (meshcut::Range r : p.ranges) {
                    if (b.part[static_cast<size_t>(c.part[r.mesh])] < 0) continue;
                    const auto from = p.index.begin() + r.firstIndex;
                    r.firstIndex = static_cast<uint32_t>(index.size());
                    index.insert(index.end(), from, from + r.indexCount);
                    ranges.push_back(r);
                }
                p.index = std::move(index);
                p.ranges = std::move(ranges);
            }
        }
    }
    // Every class's body, whole, its only piece `whole`.
    bool Build(slicedraw::Body* b, int joints, uint32_t whole, const char** why) {
        classes_.clear();
        rows_.clear();
        full_ = false;
        options_ = meshcut::Options{};
        options_.core = true;
        options_.sides = true;         // the pieces are the physics': what is on each side is given out here
        options_.lattice = kGoreCell;
        options_.maxTriangles = 2000000;
        options_.cancelled = cancelled;
        options_.cancelledArg = cancelledArg;
        std::vector<int> classes = b->cls;
        std::sort(classes.begin(), classes.end());
        classes.erase(std::unique(classes.begin(), classes.end()), classes.end());
        for (const int cls : classes) {
            if (cancelled && cancelled(cancelledArg)) {
                classes_.clear();
                *why = "given up";
                return false;
            }
            classes_.emplace_back();
            Class& c = classes_.back();
            static constexpr meshcut::Lane kLanes[] = {{1, meshcut::Rule::Nearest},   {3, meshcut::Rule::Direction},
                                                       {3, meshcut::Rule::Direction}, {3, meshcut::Rule::Direction},
                                                       {2, meshcut::Rule::Lerp},      {4, meshcut::Rule::Lerp}};
            std::vector<meshcut::MeshView> views;
            for (size_t i = 0; i < b->parts.size(); ++i) {
                if (b->cls[i] != cls) continue;
                slicedraw::Decoded& d = b->parts[i];
                for (float& v : d.lane) v = std::isfinite(v) ? v : 0.0f;
                if (i < b->gore.size() && b->gore[i]) {  // no skin of his: what his faces look like
                    if (c.gorePart < 0 && c.look.Make(d, b->raw[i].index)) {
                        c.gorePart = static_cast<int>(i);
                        c.goreClockwise = Clockwise(d, b->raw[i].index);
                    }
                    continue;
                }
                meshcut::MeshView v;
                v.positions = d.position.data();
                v.vertexCount = d.Vertices();
                v.joints = d.joint.data();
                v.weights = d.weight.data();
                v.attributes = d.lane.data();
                v.attributeStride = slicedraw::kLaneFloats * 4;
                v.lanes = kLanes;
                v.laneCount = 6;
                v.indices = b->raw[i].index.data();
                v.indexCount = static_cast<uint32_t>(b->raw[i].index.size());
                v.clockwise = Clockwise(d, b->raw[i].index);
                views.push_back(v);
                c.part.push_back(static_cast<int>(i));
            }
            if (views.empty()) {
                classes_.pop_back();
                continue;
            }
            if (!meshcut::BuildBody(views.data(), static_cast<int>(views.size()), static_cast<uint32_t>(joints), options_,
                                    &Scratch(), &c.body, why)) {
                classes_.clear();
                return false;
            }
            c.pid[c.body.pieces[0].id] = whole;
        }
        return built() || (*why = "he has no parts", false);
    }

    // One record into every class. False: cancelled (the caller lets all of it go).
    bool Apply(const slicedraw::Body& b, const Order& o, const RoleRig& rig, Report* rep) {
        *rep = Report{};
        std::vector<meshcut::M34> palette(static_cast<size_t>(rig.joints));
        for (int j = 0; j < rig.joints; ++j) {
            float r[12];
            rig.Row(j, o.pose.bone[rig.role[static_cast<size_t>(j)]], 1.0f, r);
            std::memcpy(palette[static_cast<size_t>(j)].m, r, sizeof(r));
        }
        for (size_t n = 0; n < classes_.size(); ++n) {
            if (!ApplyClass(b, &classes_[n], o, rig, palette, n == 0, rep)) return false;
        }
        rows_.erase(o.parent);
        return true;
    }

    // As the draw wants it: every part's new vertices and pieces, and the pieces that have any triangle.
    void Emit(slicedraw::Body* b) {
        std::vector<uint32_t> living;
        for (Class& c : classes_) {
            const meshcut::Mesh& cap = c.body.meshes[c.body.capMesh];
            std::vector<uint32_t> capAt(c.capPart.size(), 0);
            const bool flesh = gore && c.gorePart >= 0;
            if (c.gorePart >= 0) {
                slicedraw::CutMesh& out = b->cuts[static_cast<size_t>(c.gorePart)];
                const slicedraw::Decoded& d = b->parts[static_cast<size_t>(c.gorePart)];
                out.added.clear();
                out.pieces.clear();
                for (uint32_t v = 0; flesh && v < c.capPart.size(); ++v) {
                    if (!c.capFlesh[v]) continue;
                    capAt[v] = d.Vertices() + static_cast<uint32_t>(out.added.size());
                    slicedraw::NewVertex q = FaceVertex(cap, v, d, c.look.At(0.0f, 0.0f).from);
                    const float* own = &cap.attribute[static_cast<size_t>(meshcut::kCapLanes) * v + meshcut::kCapOwn];
                    std::memcpy(&q.lane[slicedraw::kLaneUv], own, 2 * sizeof(float));
                    std::memcpy(&q.lane[slicedraw::kLaneColour], own + 2, 4 * sizeof(float));
                    out.added.push_back(q);
                }
                full_ = full_ || d.Vertices() + out.added.size() > kVerticesSafe;
            }
            for (size_t i = 0; i < c.part.size(); ++i) {
                const slicedraw::Decoded& d = b->parts[static_cast<size_t>(c.part[i])];
                const meshcut::Mesh& m = c.body.meshes[i];
                slicedraw::CutMesh& out = b->cuts[static_cast<size_t>(c.part[i])];
                out.added.clear();
                out.pieces.clear();
                for (uint32_t v = m.sourceVertices; v < m.Vertices(); ++v) {
                    slicedraw::NewVertex q;
                    std::memcpy(q.position, &m.position[size_t{3} * v], sizeof(q.position));
                    std::memcpy(q.joint, &m.joint[size_t{4} * v], sizeof(q.joint));
                    std::memcpy(q.weight, &m.weight[size_t{4} * v], sizeof(q.weight));
                    std::memcpy(q.lane, &m.attribute[static_cast<size_t>(slicedraw::kLaneFloats) * v], sizeof(q.lane));
                    out.added.push_back(q);
                }
                for (uint32_t v = 0; v < c.capPart.size(); ++v) {
                    if (c.capPart[v] != static_cast<int>(i) || (flesh && c.capFlesh[v])) continue;
                    capAt[v] = d.Vertices() + static_cast<uint32_t>(out.added.size());
                    out.added.push_back(FaceVertex(cap, v, d, c.capFrom[v]));  // the look of the skin or the cloth beside it
                }
                full_ = full_ || d.Vertices() + out.added.size() > kVerticesSafe;
            }
            for (const meshcut::Piece& p : c.body.pieces) {
                const uint32_t id = c.pid[p.id];
                if (std::find(living.begin(), living.end(), id) == living.end()) living.push_back(id);
                for (const meshcut::Range& r : p.ranges) {
                    for (uint32_t t = 0; t + 2 < r.indexCount; t += 3) {
                        const uint32_t* v = &p.index[r.firstIndex + t];
                        const bool isCap = r.mesh == c.body.capMesh;
                        const bool isFlesh = isCap && flesh && c.capFlesh[v[0]];
                        const size_t part = isCap ? static_cast<size_t>(c.capPart[v[0]]) : r.mesh;
                        std::vector<uint32_t>& to = IndexOf(&b->cuts[static_cast<size_t>(isFlesh ? c.gorePart : c.part[part])], id);
                        uint32_t q[3] = {v[0], v[1], v[2]};
                        if (isCap) {
                            for (uint32_t& x : q) x = capAt[x];
                        }
                        if (isFlesh ? c.goreClockwise : c.body.meshes[part].clockwise) std::swap(q[1], q[2]);
                        to.insert(to.end(), q, q + 3);
                    }
                }
            }
        }
        std::sort(living.begin(), living.end());
        for (size_t i = 0; i < b->cuts.size(); ++i) {
            std::sort(b->cuts[i].pieces.begin(), b->cuts[i].pieces.end(),
                      [](const slicedraw::CutMesh::Piece& x, const slicedraw::CutMesh::Piece& y) { return x.id < y.id; });
        }
        b->living = std::move(living);
        size_t rows = 0;
        for (const uint32_t id : b->living) {
            if (!rows_.count(id)) rows_[id] = slicedraw::JointsOf(id, b->parts, b->cuts).size();
            rows += rows_[id];
        }
        full_ = full_ || rows > static_cast<size_t>(kRowsSafe);
    }

    // The same corners' order as the game's: its faces seen from outside, by the normals it gives them.
    static bool Clockwise(const slicedraw::Decoded& d, const std::vector<uint16_t>& index) {
        double with = 0.0;
        for (size_t t = 0; t + 2 < index.size(); t += 3) {
            const float *a = &d.position[size_t{3} * index[t]], *b = &d.position[size_t{3} * index[t + 1]], *c = &d.position[size_t{3} * index[t + 2]];
            const Vec3 n = ragdoll::Cross(ragdoll::V3(b[0] - a[0], b[1] - a[1], b[2] - a[2]), ragdoll::V3(c[0] - a[0], c[1] - a[1], c[2] - a[2]));
            for (int k = 0; k < 3; ++k) {
                const float* u = &d.lane[static_cast<size_t>(slicedraw::kLaneFloats) * index[t + static_cast<size_t>(k)] + slicedraw::kLaneUnit];
                with += ragdoll::Dot(n, ragdoll::V3(u[0], u[1], u[2]));
            }
        }
        return with < 0.0;
    }

private:
    struct Class {
        std::vector<int> part;  // slicedraw::Body's number of each of `body.meshes`
        meshcut::Body body;     // one piece for each of the physics' that has skin here
        std::map<uint32_t, uint32_t> pid;  // by its piece's id: the physics' id
        std::vector<int> capPart;          // by vertex of the cut faces: which part draws it
        std::vector<uint32_t> capFrom;     // and the vertex of that part it looks like
        std::vector<uint8_t> capFlesh;     // it is in a limb or the trunk, not in a pad or a brim beside them
        int gorePart = -1;                 // slicedraw::Body's number of his gore in this class
        bool goreClockwise = false;
        Gore look;
    };
    static slicedraw::NewVertex FaceVertex(const meshcut::Mesh& cap, uint32_t v, const slicedraw::Decoded& d, uint32_t from) {
        slicedraw::NewVertex q;
        std::memcpy(q.position, &cap.position[size_t{3} * v], sizeof(q.position));
        std::memcpy(q.joint, &cap.joint[size_t{4} * v], sizeof(q.joint));
        std::memcpy(q.weight, &cap.weight[size_t{4} * v], sizeof(q.weight));
        std::memcpy(q.lane, &d.lane[static_cast<size_t>(slicedraw::kLaneFloats) * from], sizeof(q.lane));
        const float* a = &cap.attribute[static_cast<size_t>(meshcut::kCapLanes) * v + meshcut::kCapNormal];
        const Vec3 normal = ragdoll::Unit(ragdoll::V3(a[0], a[1], a[2]), ragdoll::V3(0, 0, 1));
        const Vec3 t = ragdoll::Perpendicular(normal), s = ragdoll::Cross(normal, t);
        const Vec3 unit[3] = {normal, t, s};
        for (int u = 0; u < 3 && u < d.units; ++u) {
            q.lane[slicedraw::kLaneUnit + 3 * u] = unit[u].x;
            q.lane[slicedraw::kLaneUnit + 3 * u + 1] = unit[u].y;
            q.lane[slicedraw::kLaneUnit + 3 * u + 2] = unit[u].z;
        }
        return q;
    }
    // Where the plane is in his body: the limb nearest a place, of those the blade divided. Two limbs whose pieces are
    // the same on both sides are one.
    struct Flesh {
        struct Limb {
            Vec3 a, b;
            float radius;  // m
            uint32_t pair;
        };
        struct Pair {
            uint32_t side[2];
        };
        std::vector<Limb> limb;  // of those the blade divided
        std::vector<Limb> all;
        std::vector<Pair> pair;
        explicit Flesh(const Order& o) {
            using namespace ragdoll;
            static constexpr struct {
                int role, to;
                float radius;
            } kLimbs[] = {{kPelvis, kAbdomen, 0.15f},  {kAbdomen, kChest, 0.14f},   {kChest, kNeck, 0.15f},     {kNeck, kHead, 0.06f},
                          {kHead, kHead, 0.11f},       {kUpperArmL, kForearmL, 0.06f}, {kForearmL, kHandL, 0.05f}, {kHandL, kHandL, 0.06f},
                          {kUpperArmR, kForearmR, 0.06f}, {kForearmR, kHandR, 0.05f}, {kHandR, kHandR, 0.06f},   {kThighL, kShinL, 0.09f},
                          {kShinL, kFootL, 0.06f},     {kFootL, kFootL, 0.07f},     {kThighR, kShinR, 0.09f},   {kShinR, kFootR, 0.06f},
                          {kFootR, kFootR, 0.07f}};
            for (const auto& l : kLimbs) {
                const uint32_t down = o.pieceOf[0][l.role], up = o.pieceOf[1][l.role];
                all.push_back({o.pose.bone[l.role].p, o.pose.bone[l.to].p, l.radius + (l.role <= kChest ? 0.06f : 0.03f), 0});
                if (down == up) continue;
                uint32_t p = 0;
                while (p < pair.size() && (pair[p].side[0] != down || pair[p].side[1] != up)) ++p;
                if (p == pair.size()) pair.push_back({{down, up}});
                limb.push_back({o.pose.bone[l.role].p, o.pose.bone[l.to].p, l.radius, p});
            }
            if (pair.empty()) pair.push_back({{o.pieceOf[0][kPelvis], o.pieceOf[1][kPelvis]}});
        }
        // `p` is in one of them, `share` of the way out from its middle at most.
        static bool Within(const std::vector<Limb>& limb, Vec3 p, float share) {
            for (const Limb& l : limb) {
                const Vec3 d = l.b - l.a;
                const float n = ragdoll::Dot(d, d), t = n > 0.0f ? std::clamp(ragdoll::Dot(p - l.a, d) / n, 0.0f, 1.0f) : 0.0f;
                if (ragdoll::Length(p - l.a - d * t) < share * l.radius) return true;
            }
            return false;
        }
        static float Outside(void* self, meshcut::V3 at) {
            float least = 1e30f;
            for (const Limb& l : static_cast<const Flesh*>(self)->limb) {
                const Vec3 d = l.b - l.a, p = ragdoll::V3(at.x, at.y, at.z) - l.a;
                const float n = ragdoll::Dot(d, d), t = n > 0.0f ? std::clamp(ragdoll::Dot(p, d) / n, 0.0f, 1.0f) : 0.0f;
                least = std::fmin(least, ragdoll::Length(p - d * t) - 0.65f * l.radius);
            }
            return least;
        }
        static bool In(void* self, meshcut::V3 at) { return Within(static_cast<const Flesh*>(self)->all, ragdoll::V3(at.x, at.y, at.z), 1.0f); }
        static uint32_t Ask(void* self, meshcut::V3 at) {
            const Flesh& f = *static_cast<const Flesh*>(self);
            uint32_t best = 0;
            float least = 1e30f;
            if (f.pair.size() == 1) return 0;
            for (const Limb& l : f.limb) {
                const Vec3 d = l.b - l.a, p = ragdoll::V3(at.x, at.y, at.z) - l.a;
                const float n = ragdoll::Dot(d, d), t = n > 0.0f ? std::clamp(ragdoll::Dot(p, d) / n, 0.0f, 1.0f) : 0.0f;
                const float far_ = ragdoll::Length(p - d * t) - l.radius;
                if (far_ < least) least = far_, best = l.pair;
            }
            return best;
        }
    };
    using Key = std::pair<uint32_t, uint32_t>;  // mesh, submesh
    using Soup = std::map<Key, std::vector<uint32_t>>;

    meshcut::Scratch& Scratch() { return scratch ? *scratch : own_; }

    static std::vector<uint32_t>& IndexOf(slicedraw::CutMesh* c, uint32_t id) {
        for (auto& p : c->pieces) {
            if (p.id == id) return p.index;
        }
        c->pieces.push_back({id, {}});
        return c->pieces.back().index;
    }

    bool ApplyClass(const slicedraw::Body& b, Class* c, const Order& o, const RoleRig& rig, const std::vector<meshcut::M34>& palette,
                    bool finest, Report* rep) {
        meshcut::Body& body = c->body;
        size_t at = 0;
        while (at < body.pieces.size() && c->pid[body.pieces[at].id] != o.parent) ++at;
        if (at == body.pieces.size()) return true;  // none of its skin in this class
        ++rep->classes;
        const meshcut::V3 n{o.normal.x, o.normal.y, o.normal.z}, point{o.point.x, o.point.y, o.point.z};
        std::vector<float> dist(body.welds.size(), NAN);
        const auto away = [&](uint32_t weld) {
            if (weld >= dist.size()) dist.resize(body.welds.size(), NAN);
            float& d = dist[weld];
            if (std::isnan(d)) {
                const meshcut::Weld& w = body.welds[weld];
                d = meshcut::Dot(n, meshcut::detail::ApplyPoint(meshcut::detail::Blend(w.j, w.w, w.n, palette.data()), w.p) - point);
                if (!std::isfinite(d)) d = 0.0f;
            }
            return d;
        };
        const auto roleOf = [&](uint32_t weld) { return static_cast<int>(rig.role[body.welds[weld].j[0]]); };
        const auto divides = [&](int role) { return o.pieceOf[0][role] != o.pieceOf[1][role]; };
        // The piece a triangle goes with: by two of its three corners' roles, on `side` (or its own: -1).
        const auto pieceFor = [&](const meshcut::Mesh& m, const uint32_t* t, int side) {
            uint32_t id[3];
            const float d = side < 0 ? away(m.weld[t[0]]) + away(m.weld[t[1]]) + away(m.weld[t[2]]) : 0.0f;
            const int s = side < 0 ? (d > 0.0f ? 1 : 0) : side;
            for (int k = 0; k < 3; ++k) id[k] = o.pieceOf[s][roleOf(m.weld[t[k]])];
            return id[1] == id[2] ? id[1] : id[0];
        };
        const auto areaOf = [&](const meshcut::Mesh& m, const uint32_t* t) {
            const auto p = [&](uint32_t v) { return meshcut::V3{m.position[size_t{3} * v], m.position[size_t{3} * v + 1], m.position[size_t{3} * v + 2]}; };
            return 0.5f * meshcut::Len(meshcut::Cross(p(t[1]) - p(t[0]), p(t[2]) - p(t[0])));
        };

        // 1. What the plane meets but the blade did not divide (the arm beside the cut waist) stays whole.
        std::map<uint32_t, Soup> made;
        std::set<uint32_t> skin;  // those of the physics' pieces that have some
        {
            meshcut::Piece& p = body.pieces[at];
            std::vector<uint32_t> index;
            std::vector<meshcut::Range> ranges;
            index.reserve(p.index.size());
            for (const meshcut::Range& r : p.ranges) {
                const meshcut::Mesh& m = body.meshes[r.mesh];
                meshcut::Range q{r.mesh, r.submesh, static_cast<uint32_t>(index.size()), 0};
                for (uint32_t t = 0; t < r.indexCount; t += 3) {
                    const uint32_t* v = &p.index[r.firstIndex + t];
                    bool whole = true;
                    float lo = 1e30f, hi = -1e30f;
                    for (int k = 0; k < 3; ++k) {
                        whole = whole && !divides(roleOf(m.weld[v[k]]));
                        lo = std::fmin(lo, away(m.weld[v[k]]));
                        hi = std::fmax(hi, away(m.weld[v[k]]));
                    }
                    if (whole && lo < options_.snap && hi > -options_.snap) {
                        const uint32_t id = pieceFor(m, v, -1);
                        std::vector<uint32_t>& to = made[id][{r.mesh, r.submesh}];
                        to.insert(to.end(), v, v + 3);
                        skin.insert(id);
                    } else {
                        index.insert(index.end(), v, v + 3);
                    }
                }
                q.indexCount = static_cast<uint32_t>(index.size()) - q.firstIndex;
                if (q.indexCount) ranges.push_back(q);
            }
            p.index = std::move(index);
            p.ranges = std::move(ranges);
        }

        // 2. The plane. A face goes with the limb it is in, not with the cloth round it.
        const uint32_t mine = body.pieces[at].id;
        const Flesh flesh(o);
        meshcut::Options options = options_;
        options.partAt = Flesh::Ask;
        options.inBody = Flesh::In;
        options.fleshAt = Flesh::Outside;
        options.partArg = const_cast<Flesh*>(&flesh);
        meshcut::CutReport cut;
        std::vector<uint32_t> before;
        for (const meshcut::Mesh& m : body.meshes) before.push_back(m.Vertices());
        const meshcut::Status st = body.pieces[at].index.empty()
                                       ? meshcut::Status::Missed
                                       : meshcut::Cut(&body, mine, meshcut::Plane{point, n}, palette.data(), static_cast<uint32_t>(rig.joints),
                                                      options, &Scratch(), &cut);
        if (st == meshcut::Status::Cancelled) return false;
        std::vector<std::pair<uint32_t, int>> parts;  // its pieces now, each with its side (-1: both)
        if (st == meshcut::Status::Cut) {
            ++rep->divided;
            for (const uint32_t id : cut.above) parts.push_back({id, 1});
            for (const uint32_t id : cut.below) parts.push_back({id, 0});
            DressCaps(b, c, before, parts, flesh, palette);
            rep->capTriangles += static_cast<int>(cut.capTriangles);
            if (finest) {
                rep->capArea = cut.capArea;
                for (const meshcut::LoopReport& l : cut.loops) {
                    ++rep->fates[static_cast<int>(l.fate)];
                    rep->open += l.fate == meshcut::Fate::LeftOpen ? l.length : 0.0f;
                }
            }
        } else {
            parts.push_back({mine, -1});
            rep->refused = cut.why && cut.why[0] ? cut.why : meshcut::StatusName(st);
        }

        // 3. Each connected part of his skin to the piece most of it belongs to; a face to its limb's.
        std::vector<uint32_t> ids;  // the physics' pieces on a side
        std::vector<float> votes;
        for (const auto& part : parts) {
            const meshcut::Piece* p = body.Find(part.first);
            if (!p) continue;
            up_.resize(body.welds.size());
            for (uint32_t i = 0; i < up_.size(); ++i) up_[i] = i;
            const auto root = [&](uint32_t i) {
                while (up_[i] != i) i = up_[i] = up_[up_[i]];
                return i;
            };
            const auto faceOf = [&](const meshcut::Range& r, uint32_t v) {  // kNone: it goes with the skin it closes
                const uint32_t had = before[body.capMesh];
                return r.mesh == body.capMesh && v >= had && v - had < cut.capPart.size() ? cut.capPart[v - had] : meshcut::kNone;
            };
            for (const meshcut::Range& r : p->ranges) {
                const meshcut::Mesh& m = body.meshes[r.mesh];
                for (uint32_t t = 0; t < r.indexCount; t += 3) {
                    const uint32_t* v = &p->index[r.firstIndex + t];
                    if (faceOf(r, v[0]) != meshcut::kNone) continue;
                    const uint32_t a = root(m.weld[v[0]]);
                    up_[root(m.weld[v[1]])] = a;
                    up_[root(m.weld[v[2]])] = a;
                }
            }
            ids.clear();
            for (int side = 0; side < 2; ++side) {
                for (int k = 0; k < kRoles; ++k) {
                    const uint32_t id = o.pieceOf[side][k];
                    if ((part.second < 0 || part.second == side) && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
                }
            }
            shell_.assign(body.welds.size(), meshcut::kNone);
            votes.clear();
            const auto shellOf = [&](uint32_t weld) {
                uint32_t& s = shell_[root(weld)];
                if (s == meshcut::kNone) {
                    s = static_cast<uint32_t>(votes.size() / ids.size());
                    votes.resize(votes.size() + ids.size(), 0.0f);
                }
                return s;
            };
            for (const meshcut::Range& r : p->ranges) {
                const meshcut::Mesh& m = body.meshes[r.mesh];
                for (uint32_t t = 0; t < r.indexCount; t += 3) {
                    const uint32_t* v = &p->index[r.firstIndex + t];
                    if (faceOf(r, v[0]) != meshcut::kNone) continue;
                    const size_t id = static_cast<size_t>(std::find(ids.begin(), ids.end(), pieceFor(m, v, part.second)) - ids.begin());
                    const uint32_t s = shellOf(m.weld[v[0]]);
                    if (id < ids.size()) votes[s * ids.size() + id] += areaOf(m, v);
                }
            }
            for (const meshcut::Range& r : p->ranges) {
                const meshcut::Mesh& m = body.meshes[r.mesh];
                uint32_t last = meshcut::kNone;
                std::vector<uint32_t>* to = nullptr;
                for (uint32_t t = 0; t < r.indexCount; t += 3) {
                    const uint32_t* v = &p->index[r.firstIndex + t];
                    const uint32_t face = faceOf(r, v[0]);
                    uint32_t id = 0;
                    if (face != meshcut::kNone) {
                        id = flesh.pair[face].side[part.second];
                    } else {
                        const float* w = &votes[shellOf(m.weld[v[0]]) * ids.size()];
                        id = ids[static_cast<size_t>(std::max_element(w, w + ids.size()) - w)];
                        skin.insert(id);
                    }
                    if (!to || id != last) to = &made[last = id][{r.mesh, r.submesh}];
                    to->insert(to->end(), v, v + 3);
                }
            }
        }
        // 4. A piece of the physics' with no skin (one robe round both legs; a plane the mesh refused): its joints' own
        // triangles are taken from the others.
        std::vector<uint32_t> wanted;
        for (int s = 0; s < 2; ++s) {
            for (int k = 0; k < kRoles; ++k) {
                if (std::find(wanted.begin(), wanted.end(), o.pieceOf[s][k]) == wanted.end()) wanted.push_back(o.pieceOf[s][k]);
            }
        }
        for (const uint32_t id : wanted) {
            if (skin.count(id)) continue;
            Soup out;
            float area = 0.0f;
            const auto scan = [&](bool take) {
                for (auto& m : made) {
                    for (auto& s : m.second) {
                        std::vector<uint32_t> keep;
                        const meshcut::Mesh& mesh = body.meshes[s.first.first];
                        for (size_t t = 0; t < s.second.size(); t += 3) {
                            const uint32_t* v = &s.second[t];
                            const bool its = pieceFor(mesh, v, -1) == id;
                            if (!take) {
                                area += its ? areaOf(mesh, v) : 0.0f;
                                continue;
                            }
                            std::vector<uint32_t>& to = its ? out[s.first] : keep;
                            to.insert(to.end(), v, v + 3);
                        }
                        if (take) s.second = std::move(keep);
                    }
                }
            };
            scan(false);
            if (!(area > 0.002f)) continue;  // m2: nothing worth a piece
            scan(true);
            ++rep->byRole;
            for (auto& s : out) {
                std::vector<uint32_t>& to = made[id][s.first];
                to.insert(to.end(), s.second.begin(), s.second.end());
            }
        }

        // 5. In their place.
        for (const auto& part : parts) {
            meshcut::Drop(&body, part.first);
            c->pid.erase(part.first);
        }
        c->pid.erase(mine);
        for (const auto& m : made) {
            meshcut::Piece p;
            p.id = body.nextId++;
            p.parent = mine;
            for (const auto& s : m.second) {
                if (s.second.empty()) continue;
                p.ranges.push_back({s.first.first, s.first.second, static_cast<uint32_t>(p.index.size()), static_cast<uint32_t>(s.second.size())});
                p.index.insert(p.index.end(), s.second.begin(), s.second.end());
            }
            if (p.index.empty()) continue;
            c->pid[p.id] = m.first;
            body.pieces.push_back(std::move(p));
        }
        return true;
    }

    // The new cut faces' vertices: which part's mesh and material they are drawn with. One the plane made in an old
    // face goes with that; a new face with the part most of its edge is of, whose box (16-bit places) holds it.
    void DressCaps(const slicedraw::Body& b, Class* c, const std::vector<uint32_t>& before, const std::vector<std::pair<uint32_t, int>>& parts,
                   const Flesh& flesh, const std::vector<meshcut::M34>& palette) {
        meshcut::Body& body = c->body;
        meshcut::Mesh& cap = body.meshes[body.capMesh];
        const uint32_t had = static_cast<uint32_t>(c->capPart.size()), all = cap.Vertices();
        if (all == had) return;
        c->capPart.resize(all, -1);
        c->capFrom.resize(all, 0);
        c->capFlesh.resize(all, 0);
        std::vector<uint32_t> up(all - had);
        for (uint32_t i = 0; i < up.size(); ++i) up[i] = i;
        const auto find = [&](uint32_t i) {
            while (up[i] != i) i = up[i] = up[up[i]];
            return i;
        };
        for (const auto& part : parts) {
            const meshcut::Piece* p = body.Find(part.first);
            for (const meshcut::Range& r : p ? p->ranges : std::vector<meshcut::Range>{}) {
                if (r.mesh != body.capMesh) continue;
                for (uint32_t t = 0; t < r.indexCount; t += 3) {
                    const uint32_t* v = &p->index[r.firstIndex + t];
                    const uint32_t old = std::min({v[0], v[1], v[2]});
                    for (int k = 0; k < 3; ++k) {
                        if (v[k] < had) continue;
                        if (old < had) {
                            c->capPart[v[k]] = c->capPart[old];
                            c->capFrom[v[k]] = c->capFrom[old];
                            c->capFlesh[v[k]] = c->capFlesh[old];
                        } else {
                            up[find(v[k] - had)] = find(old - had);
                        }
                    }
                }
            }
        }
        struct Face {
            float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
            int part = 0;
            uint32_t from = 0;
            std::vector<uint32_t> vertex;
            bool flesh = false;
        };
        std::map<uint32_t, Face> faces;
        for (uint32_t v = had; v < all; ++v) {
            if (c->capPart[v] >= 0) continue;
            Face& f = faces[find(v - had)];
            f.vertex.push_back(v);
            if (!f.flesh) {
                const meshcut::V3 p = meshcut::Pose(cap, v, palette.data());
                f.flesh = Flesh::Within(flesh.limb, ragdoll::V3(p.x, p.y, p.z), 0.75f);
            }
            for (int k = 0; k < 3; ++k) {
                f.lo[k] = std::fmin(f.lo[k], cap.position[size_t{3} * v + k]);
                f.hi[k] = std::fmax(f.hi[k], cap.position[size_t{3} * v + k]);
            }
        }
        for (auto& it : faces) {
            Face& f = it.second;
            if (f.flesh && c->gorePart >= 0) Paint(c->look, f.vertex, &cap);
            long long best = -1;
            for (size_t i = 0; i < c->part.size(); ++i) {
                if (static_cast<size_t>(c->part[i]) < b.part.size() && b.part[static_cast<size_t>(c->part[i])] < 0) continue;  // drawn no more
                const slicedraw::RawMesh& raw = b.raw[static_cast<size_t>(c->part[i])];
                const meshcut::Mesh& m = body.meshes[i];
                bool holds = true;
                for (int k = 0; k < 3 && raw.streams[0].format == slicedraw::kPos16; ++k) {
                    holds = holds && f.lo[k] * 100.0f >= raw.offset[k] - raw.scale && f.hi[k] * 100.0f <= raw.offset[k] + raw.scale;
                }
                long long near_ = 0;
                for (uint32_t v = before[i]; v < m.Vertices(); ++v) {
                    bool in = true;
                    for (int k = 0; k < 3; ++k) {
                        in = in && m.position[size_t{3} * v + k] > f.lo[k] - 0.005f && m.position[size_t{3} * v + k] < f.hi[k] + 0.005f;
                    }
                    near_ += in ? 1 : 0;
                }
                const long long score = near_ + (holds ? 1000000 : 0);
                if (score > best) best = score, f.part = static_cast<int>(i);
            }
            const slicedraw::Decoded& d = b.parts[static_cast<size_t>(c->part[static_cast<size_t>(f.part)])];
            float nearest = 1e30f;
            for (uint32_t v = 0; v < d.Vertices(); ++v) {
                float e = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float x = d.position[size_t{3} * v + k] - 0.5f * (f.lo[k] + f.hi[k]);
                    e += x * x;
                }
                if (e < nearest) nearest = e, f.from = v;
            }
        }
        for (uint32_t v = had; v < all; ++v) {
            if (c->capPart[v] >= 0) continue;
            const Face& f = faces[find(v - had)];
            c->capPart[v] = f.part;
            c->capFrom[v] = f.from;
            c->capFlesh[v] = f.flesh ? 1 : 0;
        }
    }

    // A new face's own lanes: where each of its vertices is on his gore's texture (SliceGore.h).
    static void Paint(const Gore& look, const std::vector<uint32_t>& vertex, meshcut::Mesh* cap) {
        constexpr int kWays = 48;
        const auto lane = [&](uint32_t v) { return &cap->attribute[static_cast<size_t>(meshcut::kCapLanes) * v]; };
        float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f}, rim[kWays] = {};
        for (const uint32_t v : vertex) {
            for (int k = 0; k < 2; ++k) {
                lo[k] = std::fmin(lo[k], lane(v)[meshcut::kCapU + k]);
                hi[k] = std::fmax(hi[k], lane(v)[meshcut::kCapU + k]);
            }
        }
        const float mx = 0.5f * (lo[0] + hi[0]), my = 0.5f * (lo[1] + hi[1]);
        const auto way = [&](float x, float y) { return std::atan2(y, x) / 6.2831853f * kWays; };
        for (const uint32_t v : vertex) {
            const float* a = lane(v);
            if (a[meshcut::kCapEdge] > 1.0e-4f) continue;
            const float x = a[meshcut::kCapU] - mx, y = a[meshcut::kCapV] - my;
            float& r = rim[(static_cast<int>(std::lround(way(x, y))) + kWays) % kWays];
            r = std::fmax(r, std::hypot(x, y));
        }
        float area = 0.0f, least = 1e30f, most = 0.0f;
        for (int k = 0; k < kWays; ++k) {  // a way no corner of the outline lies in: between its neighbours
            if (rim[k] > 0.0f) continue;
            int a = 1, z = 1;
            while (a < kWays && !(rim[(k + kWays - a) % kWays] > 0.0f)) ++a;
            while (z < kWays && !(rim[(k + z) % kWays] > 0.0f)) ++z;
            if (a == kWays) break;
            rim[k] = -(rim[(k + kWays - a) % kWays] * static_cast<float>(z) + rim[(k + z) % kWays] * static_cast<float>(a)) / static_cast<float>(a + z);
        }
        for (float& r : rim) {
            r = std::fabs(r);
            area += 0.5f * r * r * 6.2831853f / kWays;
            least = std::fmin(least, r);
            most = std::fmax(most, r);
        }
        const bool limb = area < 0.018f && least > 0.35f * most;
        for (const uint32_t v : vertex) {
            float* a = lane(v);
            const float x = a[meshcut::kCapU] - mx, y = a[meshcut::kCapV] - my, at = way(x, y) + kWays, i = std::floor(at);
            const int k = static_cast<int>(i) % kWays;
            const float r = rim[k] + (rim[(k + 1) % kWays] - rim[k]) * (at - i);
            const Gore::Look l = limb ? look.Disc(std::atan2(y, x), std::hypot(x, y) / std::fmax(r, 1.0e-4f)) : look.Meat(a[meshcut::kCapU], a[meshcut::kCapV]);
            std::memcpy(a + meshcut::kCapOwn, l.uv, sizeof(l.uv));
            std::memcpy(a + meshcut::kCapOwn + 2, l.colour, sizeof(l.colour));
        }
    }

    std::vector<Class> classes_;
    std::vector<uint32_t> up_, shell_;  // ApplyClass's, by weld
    std::map<uint32_t, size_t> rows_;  // by piece: the joints it uses
    meshcut::Scratch own_;
    meshcut::Options options_;
    bool full_ = false;
};

// --- The ground under the pieces ---------------------------------------------------------------------------

inline constexpr int kGrid = 5;

// kGrid x kGrid heights (cm, by rows of y; NAN where a ray met nothing) about (cx, cy) into a field in metres. One
// that stands over its neighbours (a man, a crate, a branch) is a hole, and a hole takes the mean of those beside it.
inline bool FieldOf(const float* heights, float cx, float cy, float spacing, ragdoll::Ground* out) {
    constexpr float kSpike = 40.0f;  // cm over the middle of the eight around it
    float h[kGrid * kGrid];
    int good = 0;
    for (int y = 0; y < kGrid; ++y) {
        for (int x = 0; x < kGrid; ++x) {
            const float v = heights[y * kGrid + x];
            float near_[9];
            int n = 0;
            for (int j = std::max(0, y - 1); j <= std::min(kGrid - 1, y + 1); ++j) {
                for (int i = std::max(0, x - 1); i <= std::min(kGrid - 1, x + 1); ++i) {
                    if (std::isfinite(heights[j * kGrid + i])) near_[n++] = heights[j * kGrid + i];
                }
            }
            std::sort(near_, near_ + n);
            h[y * kGrid + x] = std::isfinite(v) && n >= 3 && v <= near_[(n - 1) / 2] + kSpike ? v : NAN;
            good += std::isfinite(h[y * kGrid + x]) ? 1 : 0;
        }
    }
    if (good < 6 || !(spacing > 0.0f)) return false;
    for (int round = 0; good < kGrid * kGrid && round < 2 * kGrid; ++round) {
        float next[kGrid * kGrid];
        std::memcpy(next, h, sizeof(next));
        for (int y = 0; y < kGrid; ++y) {
            for (int x = 0; x < kGrid; ++x) {
                if (std::isfinite(h[y * kGrid + x])) continue;
                float sum = 0.0f;
                int n = 0;
                for (int j = std::max(0, y - 1); j <= std::min(kGrid - 1, y + 1); ++j) {
                    for (int i = std::max(0, x - 1); i <= std::min(kGrid - 1, x + 1); ++i) {
                        if (std::isfinite(h[j * kGrid + i])) sum += h[j * kGrid + i], ++n;
                    }
                }
                if (n) next[y * kGrid + x] = sum / static_cast<float>(n), ++good;
            }
        }
        std::memcpy(h, next, sizeof(h));
    }
    ragdoll::Ground g;
    g.kind = ragdoll::Ground::Kind::Field;
    g.nx = g.ny = kGrid;
    g.cell = spacing * 0.01f;
    g.originX = (cx - spacing * (kGrid / 2)) * 0.01f;
    g.originY = (cy - spacing * (kGrid / 2)) * 0.01f;
    for (int i = 0; i < kGrid * kGrid; ++i) g.height[i] = h[i] * 0.01f;
    *out = g;
    return true;
}

// --- The blades' last images -----------------------------------------------------------------------------

// In the world (m). A body opened now is read from the stroke's beginning, not from the kill.
class Images {
public:
    static constexpr int kKept = 40;
    static constexpr double kBack = 0.4;  // s
    void Add(int blade, const pieces::BladeImage& i) {
        Ring& r = ring_[blade];
        r.image[r.count++ % kKept] = i;
    }
    void Feed(double now, Vec3 anchor, pieces::StrokeReader* to) const {
        for (int b = 0; b < pieces::kBlades; ++b) {
            const Ring& r = ring_[b];
            for (uint32_t k = r.count > kKept ? r.count - kKept : 0; k < r.count; ++k) {
                if (now - r.image[k % kKept].t <= kBack) to->Feed(b, Local(r.image[k % kKept], anchor));
            }
        }
    }
    static pieces::BladeImage Local(pieces::BladeImage i, Vec3 anchor) {
        i.hilt = i.hilt - anchor;
        i.tip = i.tip - anchor;
        return i;
    }

private:
    struct Ring {
        pieces::BladeImage image[kKept];
        uint32_t count = 0;
    } ring_[pieces::kBlades];
};

}  // namespace tsv::slicekill
