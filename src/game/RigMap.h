#pragma once

// The role map under the VR body (docs/JIN-APPEARANCE.md 3, docs/SAMURAI-CREATOR-RESEARCH.md 10.5
// step 1): the VR body on a rig that is not the hero's 655 joints, the Legends heroine's 658 first.
// Pure: no game or Windows code, tested in tests/hero_rig_selftest.cpp.
//
// The mod's body code (the eye, the spine, the arms, the legs, the fingers, the weapons, the head
// hide's collapse, about 44 files) addresses the hero's joints by his numbers. Instead of changing
// every one of them, the pose hook runs them on a copy in his order: Gather puts each joint of the
// other rig at his number by its name's hash (590 of her 658 names are his), the body code edits
// that copy as it edits his pose, and Scatter writes each shared joint back to the other rig's
// number. The other rig's own joints (her 68: her face, her forearm twist chains, her shoulder
// helpers, one of them her last joint 657) follow the change of the role joint of the innermost
// block (subtree) holding them (kHeroineBlocks: her face her head, 657 her chest, her twist chains
// her upper arm or forearm), else of the nearest shared joint before them; his own joints (65: his face and his arm and leg helpers) are stood in for by the
// nearest shared joint before them in the copy, and are never written anywhere.
//
// What it gives: every joint the VR body names (Appearance.h kRoles, 79 of 83 on her rig, the 4
// missing are optional foot helpers) at his number, at the same rest place (both rigs share the
// body: research JIN-APPEARANCE 2.3), so the solvers run unchanged. What it does not: anything that
// reads the hero's palette OUTSIDE the pose hook by his numbers (those read the other rig's joints
// at his numbers: wrong ones), his helper joints' own motion (his forearm twist 506/507 is edited in
// the copy and written nowhere: her own twist chains only follow her upper arm and forearm), a face
// animation for her joints, her eye offset (1.5 cm lower, 1 cm back: docs/FEMALE-SAMURAI.md).
// Model-space matrices, row-major, 16 floats a joint, the translation at 12..14 (the pose job's
// output, as the pose hook reads it: joint i at palette + 0x40 + i * 0x40).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "game/Appearance.h"

namespace tsv::rigmap {

inline constexpr uint32_t kJin = appearance::kJinJoints;  // 655
inline constexpr uint32_t kMost = appearance::kMostJoints;

// A rig's joint names as read from memory look like names: none 0 and no two the same (a read of
// something that is not a rig fails this). The early read of the hero's rig from his registered
// model (RigMapGame.cpp NoteHisRigEarly) keeps them only then.
inline bool NamesLookValid(const uint64_t* names, uint32_t count) {
    if (!names || count == 0) return false;
    std::vector<uint64_t> sorted(names, names + count);
    for (const uint64_t n : sorted) {
        if (n == 0) return false;
    }
    std::sort(sorted.begin(), sorted.end());
    return std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end();
}

// --- tsushimavr_rig.txt: his rig's names kept between starts ---------------------------------------
// The first hero of a start could never be the heroine: her rig is mapped by his joint names, and
// those were read only from his model worn (the early read from his registered model found no rig in
// any log: bouts 398, 403, 405, 406, 407, 409, "-1 joints"). So every start showed the Man first and
// swapped with a second dark load. His names are the same every start of the same game build, so the
// mod keeps the hashes it read in the game folder and reads them back: made by the mod on the
// player's own machine, never shipped, never needed (without it the start is as before). Kept with
// the exe's stamp: another build's file is not used.
inline constexpr const char* kRigFileName = "tsushimavr_rig.txt";
inline constexpr const char* kRigFileHead = "tsushimavr rig 1";

inline uint64_t RigSum(const uint64_t* names, uint32_t count) {
    uint64_t sum = 1469598103934665603ull;
    for (uint32_t i = 0; i < count; ++i) sum = (sum ^ names[i]) * 1099511628211ull;
    return sum;
}

inline std::string RigFileText(const std::vector<uint64_t>& names, uint64_t exe) {
    char b[64];
    std::string out = std::string(kRigFileHead) + "\n";
    std::snprintf(b, sizeof(b), "%016llx\n", static_cast<unsigned long long>(exe));
    out += b;
    for (const uint64_t n : names) {
        std::snprintf(b, sizeof(b), "%016llx\n", static_cast<unsigned long long>(n));
        out += b;
    }
    std::snprintf(b, sizeof(b), "%016llx\n",
                  static_cast<unsigned long long>(RigSum(names.data(), static_cast<uint32_t>(names.size()))));
    return out + b;
}

// False (with `why`): not this build's, cut short, changed, or not 655 names of a rig.
inline bool RigFileRead(const std::string& text, uint64_t exe, std::vector<uint64_t>* names, const char** why) {
    names->clear();
    std::vector<std::string> lines;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
        at = end + 1;
    }
    *why = "not a rig file of this version";
    if (lines.empty() || lines[0] != kRigFileHead) return false;
    *why = "cut short or too long";
    if (lines.size() != kJin + 3) return false;
    std::vector<uint64_t> v;
    for (size_t i = 1; i < lines.size(); ++i) {
        char* end = nullptr;
        *why = "not numbers";
        if (lines[i].size() != 16) return false;
        v.push_back(std::strtoull(lines[i].c_str(), &end, 16));
        if (end != lines[i].c_str() + 16) return false;
    }
    *why = "another game build's";
    if (v[0] != exe) return false;
    const std::vector<uint64_t> got(v.begin() + 1, v.end() - 1);
    *why = "changed since it was written";
    if (RigSum(got.data(), kJin) != v.back()) return false;
    *why = "its names do not read as a rig's";
    if (!NamesLookValid(got.data(), kJin)) return false;
    *names = got;
    *why = "";
    return true;
}

// A role's block on a rig: its subtree, a few joint ranges (both rigs list parents before children).
// Used to say which shared joint each of a rig's own joints follows: the innermost block holding it.
struct Range {
    int16_t first, last;  // inclusive
};
struct Block {
    const char* what;
    int16_t joint;      // the role's joint on that rig (a shared name)
    Range ranges[2];
    int rangeCount;
};

// The Legends heroine's blocks (658 joints), from her package's parent table (docs/FEMALE-SAMURAI.md
// 1.4, research/female-samurai d3e878467): her last joint 657 is a shoulder helper under her chest,
// so the trunk's blocks have it apart. Numbers only.
inline constexpr Block kHeroineBlocks[] = {
    {"hips", 2, {{2, 638}, {657, 657}}, 2},
    {"spine", 3, {{3, 608}, {657, 657}}, 2},
    {"spine1", 4, {{4, 608}, {657, 657}}, 2},
    {"spine2", 5, {{5, 604}, {657, 657}}, 2},
    {"chest", 8, {{8, 604}, {657, 657}}, 2},
    {"neck", 10, {{10, 530}, {0, -1}}, 1},
    {"skull", 15, {{15, 530}, {0, -1}}, 1},
    {"head", 16, {{16, 519}, {0, -1}}, 1},
    {"L clavicle", 531, {{531, 565}, {0, -1}}, 1},
    {"L upper arm", 532, {{532, 565}, {0, -1}}, 1},
    {"L forearm", 537, {{537, 565}, {0, -1}}, 1},
    {"L hand", 543, {{543, 565}, {0, -1}}, 1},
    {"R clavicle", 570, {{570, 604}, {0, -1}}, 1},
    {"R upper arm", 571, {{571, 604}, {0, -1}}, 1},
    {"R forearm", 576, {{576, 604}, {0, -1}}, 1},
    {"R hand", 582, {{582, 604}, {0, -1}}, 1},
    {"L hip", 609, {{609, 623}, {0, -1}}, 1},
    {"L knee", 610, {{610, 619}, {0, -1}}, 1},
    {"L ankle", 611, {{611, 614}, {0, -1}}, 1},
    {"R hip", 624, {{624, 638}, {0, -1}}, 1},
    {"R knee", 625, {{625, 634}, {0, -1}}, 1},
    {"R ankle", 626, {{626, 629}, {0, -1}}, 1},
};
inline constexpr int kHeroineBlockCount = static_cast<int>(sizeof(kHeroineBlocks) / sizeof(kHeroineBlocks[0]));

struct Map {
    uint32_t count = 0;            // the other rig's joints
    int16_t fromJin[kJin] = {};    // the other rig's joint at each of his numbers, -1 none
    int16_t standIn[kJin] = {};    // his joints it lacks: the copy's joint that stands in (his number)
    std::vector<int16_t> toJin;    // each of its joints: his number, -1 its own
    std::vector<int16_t> follows;  // its own joints: the joint of its own it follows (a shared one), -1 none
    int shared = 0, hisOnly = 0, itsOnly = 0;
    int byBlock = 0;  // its own joints whose shared joint came from a block (the rest: the nearest before)
    int16_t roles[appearance::kRoleCount] = {};  // MapRoles on it
    appearance::RigKind kind = appearance::RigKind::Partial;
    int missing = 0, moved = 0;  // needed roles missing, roles elsewhere than his
};

// The map from his rig's name hashes (655) to another's. False: a table not read, or his not 655.
// `blocks` (optional): the other rig's role blocks; each of its own joints follows the role joint of
// the innermost block holding it (a block whose joint is not a shared name, or out of the rig, is
// left out); else the nearest shared joint before it.
inline bool Build(const uint64_t* jin, uint32_t jinCount, const uint64_t* other, uint32_t count, Map* m,
                  const Block* blocks = nullptr, int blockCount = 0) {
    *m = Map{};
    if (!jin || !other || jinCount != kJin || count == 0 || count > kMost) return false;
    m->count = count;
    m->toJin.assign(count, -1);
    m->follows.assign(count, -1);
    for (uint32_t i = 0; i < kJin; ++i) {
        m->fromJin[i] = -1;
        for (uint32_t j = 0; j < count; ++j) {
            if (other[j] == jin[i] && m->toJin[j] < 0) {
                m->fromJin[i] = static_cast<int16_t>(j);
                m->toJin[j] = static_cast<int16_t>(i);
                ++m->shared;
                break;
            }
        }
    }
    int16_t last = -1;  // the nearest shared joint before, in his order
    for (uint32_t i = 0; i < kJin; ++i) {
        if (m->fromJin[i] >= 0) {
            last = static_cast<int16_t>(i);
            m->standIn[i] = static_cast<int16_t>(i);
        } else {
            ++m->hisOnly;
            m->standIn[i] = last;  // -1 only before the first shared one (his root is shared)
        }
    }
    const auto blockSize = [](const Block& b) {
        int n = 0;
        for (int k = 0; k < b.rangeCount && k < 2; ++k) n += b.ranges[k].last - b.ranges[k].first + 1;
        return n;
    };
    const auto blockUsable = [&](const Block& b) {
        if (b.joint < 0 || b.joint >= static_cast<int>(count) || m->toJin[b.joint] < 0) return false;
        for (int k = 0; k < b.rangeCount && k < 2; ++k) {
            if (b.ranges[k].first < 0 || b.ranges[k].last >= static_cast<int>(count)) return false;
        }
        return true;
    };
    int16_t before = -1;  // the nearest shared joint before, in its order
    for (uint32_t j = 0; j < count; ++j) {
        if (m->toJin[j] >= 0) {
            before = static_cast<int16_t>(j);
            continue;
        }
        ++m->itsOnly;
        m->follows[j] = before;
        int best = -1, bestSize = 1 << 30;
        for (int b = 0; blocks && b < blockCount; ++b) {
            if (!blockUsable(blocks[b])) continue;
            bool in = false;
            for (int k = 0; k < blocks[b].rangeCount && k < 2; ++k) {
                in = in || (static_cast<int>(j) >= blocks[b].ranges[k].first && static_cast<int>(j) <= blocks[b].ranges[k].last);
            }
            if (in && blockSize(blocks[b]) < bestSize) {
                best = b;
                bestSize = blockSize(blocks[b]);
            }
        }
        if (best >= 0) {
            m->follows[j] = blocks[best].joint;
            ++m->byBlock;
        }
    }
    appearance::MapRoles(other, count, m->roles);
    m->kind = appearance::Classify(m->roles, &m->missing, &m->moved);
    return true;
}

// The body can run on it through the copy: every needed role found, and each at his number in the
// copy (a role is a name: Gather puts it at his number whenever the name is shared).
inline bool Usable(const Map& m) {
    if (m.count == 0 || m.kind == appearance::RigKind::Partial) return false;
    for (int r = 0; r < appearance::kRoleCount; ++r) {
        if (m.roles[r] < 0) continue;  // an optional one (Classify said none needed is missing)
        const int16_t jin = appearance::kRoles[r].jin;
        if (jin < 0 || jin >= static_cast<int16_t>(kJin) || m.fromJin[jin] != m.roles[r]) return false;
    }
    return m.standIn[0] >= 0;
}

// The worn rig's joint for his joint number `jin`, for a reader of the worn model's palette OUTSIDE
// the pose hook (the palette at [pawn+0x278] is the worn rig's, in its own order): the same name's
// joint, else the joint standing in for it (his own joints: the nearest shared one); -1 none.
// A number that is not one of his joints is returned as it is (the root's -1, for one).
// A joint of the worn rig's own (no name of his) as HisOf gives it: kOwnBase + its number, so that no
// compare with one of his numbers matches it and no copy (655) has it, and WornOf gives it back.
inline constexpr int kOwnBase = 0x10000;

inline int WornOf(const Map& m, int jin) {
    if (jin >= kOwnBase && jin - kOwnBase < static_cast<int>(m.count)) return jin - kOwnBase;
    if (jin < 0 || jin >= static_cast<int>(kJin)) return jin;
    if (m.fromJin[jin] >= 0) return m.fromJin[jin];
    const int16_t s = m.standIn[jin];
    return s >= 0 && m.fromJin[s] >= 0 ? m.fromJin[s] : -1;
}

// The other way (WornOf's inverse), for a joint number READ from the game on the worn rig (a carried
// thing's +0xF0): his number for the same name; one of the worn rig's own joints kOwnBase + it (WornOf
// gives it back); a number that is not one of its joints (-1, 0xFFFFFFFF: on no joint) as it is.
inline int HisOf(const Map& m, int worn) {
    if (worn < 0 || worn >= static_cast<int>(m.count) || m.toJin.size() != m.count) return worn;
    const int16_t his = m.toJin[worn];
    return his >= 0 ? his : kOwnBase + worn;
}

// Its pose (count joints) into his order (655 joints).
inline void Gather(const Map& m, const float* its, float* jin) {
    for (uint32_t i = 0; i < kJin; ++i) {
        const int16_t from = m.fromJin[i];
        if (from >= 0) {
            std::memcpy(jin + i * 16, its + from * 16, 16 * sizeof(float));
        }
    }
    for (uint32_t i = 0; i < kJin; ++i) {
        if (m.fromJin[i] >= 0) continue;
        const int16_t s = m.standIn[i];
        if (s >= 0) {
            std::memcpy(jin + i * 16, jin + s * 16, 16 * sizeof(float));
        } else {
            static constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            std::memcpy(jin + i * 16, kIdentity, sizeof(kIdentity));
        }
    }
}

namespace detail {
// out = a * b (row-major, row vectors: a point p goes p * a * b).
inline void Mul(const float* a, const float* b, float* out) {
    float r[16];
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            r[i * 4 + j] = a[i * 4 + 0] * b[0 * 4 + j] + a[i * 4 + 1] * b[1 * 4 + j] + a[i * 4 + 2] * b[2 * 4 + j] +
                           a[i * 4 + 3] * b[3 * 4 + j];
        }
    }
    std::memcpy(out, r, sizeof(r));
}
// The inverse of an affine matrix (its 3x3 any invertible one). False: not invertible.
inline bool Inverse(const float* m, float* out) {
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], k = m[10];
    const float A = e * k - f * h, B = -(d * k - f * g), C = d * h - e * g;
    const float det = a * A + b * B + c * C;
    if (!(det > 1e-12f || det < -1e-12f)) return false;
    const float s = 1.0f / det;
    float r[16] = {};
    r[0] = A * s;
    r[1] = -(b * k - c * h) * s;
    r[2] = (b * f - c * e) * s;
    r[4] = B * s;
    r[5] = (a * k - c * g) * s;
    r[6] = -(a * f - c * d) * s;
    r[8] = C * s;
    r[9] = -(a * h - b * g) * s;
    r[10] = (a * e - b * d) * s;
    for (int j = 0; j < 3; ++j) r[12 + j] = -(m[12] * r[0 + j] + m[13] * r[4 + j] + m[14] * r[8 + j]);
    r[15] = 1.0f;
    std::memcpy(out, r, sizeof(r));
    return true;
}
}  // namespace detail

// The copy edited (`after`; `before` as Gather made it) back to its pose: each shared joint as the
// copy has it, each of its own joints moved as the shared joint it follows moved. Returns how many
// of its own joints were moved.
inline int Scatter(const Map& m, const float* before, const float* after, float* its) {
    for (uint32_t i = 0; i < kJin; ++i) {
        const int16_t to = m.fromJin[i];
        if (to >= 0) std::memcpy(its + to * 16, after + i * 16, 16 * sizeof(float));
    }
    int moved = 0;
    int16_t cached = -1;
    float change[16];
    bool same = true;
    for (uint32_t j = 0; j < m.count; ++j) {
        const int16_t f = m.follows.empty() ? -1 : m.follows[j];
        if (m.toJin[j] >= 0 || f < 0) continue;
        const int16_t at = m.toJin[f];  // its shared joint's number in the copy
        if (at != cached) {
            cached = at;
            same = std::memcmp(before + at * 16, after + at * 16, 16 * sizeof(float)) == 0;
            float inv[16];
            if (!same && detail::Inverse(before + at * 16, inv)) {
                detail::Mul(inv, after + at * 16, change);  // p * inv(before) * after
            } else {
                same = true;
            }
        }
        if (same) continue;
        detail::Mul(its + j * 16, change, its + j * 16);
        ++moved;
    }
    return moved;
}

}  // namespace tsv::rigmap
