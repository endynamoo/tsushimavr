#pragma once

// The rein rope probe (rein_rope_probe.txt, R0 of the reins work, 2026-12-07; the design is
// build/housekeeping/captures/REINS-RESEARCH-2026-12-07.md section 4). The rein that is seen
// is not on the horse: it is its own skeleton job of 13 joints, its world matrix at the
// horse's root, its joint 3 near Jin's posed left palm and joint 9 near the right (bouts 146
// to 155). This probe finds that job on the ridden horse, the way WatchBowJob finds the bow's,
// and logs what R1 needs to pose it: the joint order, which joints sit at the bit, the parent
// table, the order Jin, the horse and the rein are posed in within a frame, whether the rein
// is posed once per eye, and whether it turns when the drawn horse is turned (FaceHorse).
//
// The file:
//   (empty) or "log": logs only, while riding.
//   "try": also lifts one rein joint at a time 15 cm, 3 s on and 3 s off, j0 to j12 in turn
//       (78 s for all 13), from the first time the rein is seen on this ride. The owner sits
//       still in the saddle and records: each lift shows which piece of the rein a joint
//       carries, and whether a write is seen at all.
//   "try 3 9": lifts only those joints, in turn.
//
// No game code here: tested in tests/rein_attach_probe_selftest.cpp. CameraProbe.cpp reads
// and writes the game (ReinRope*).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace tsv::reinrope {

inline constexpr uint32_t kJoints = 13;        // the rein's skeleton job
inline constexpr float kOnHorseCm = 40.0f;     // its world from the ridden horse's (0 when
                                               // both are of one image; a gallop moves 17 cm
                                               // an image, and other horses' reins are metres away)
inline constexpr float kLiftCm = 15.0f;
inline constexpr uint64_t kOnMs = 3000;
inline constexpr uint64_t kCycleMs = 6000;     // 3 s on, 3 s off
inline constexpr uint64_t kOrderMs = 2000;     // the pose order is recorded this long after a mount
inline constexpr uint64_t kSummaryMs = 2000;
inline constexpr uint64_t kTableMs = 10000;
inline constexpr int kHeadJoint = 26;          // the horse's head (NativeHorse.h)
inline constexpr int kSaddleJoint = 6;

struct Plan {
    bool lift = false;
    int joints[kJoints] = {};
    int count = 0;  // joints to lift, in turn
    std::string what;
};

// The text of rein_rope_probe.txt. False (and the plan logs only) for anything not understood.
inline bool Parse(const std::string& text, Plan* plan) {
    *plan = Plan{};
    plan->what = "log only";
    std::string lower = text;
    for (char& c : lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::istringstream in(lower);
    std::vector<std::string> words;
    for (std::string w; in >> w;) {
        words.push_back(w);
    }
    if (words.empty() || (words.size() == 1 && words[0] == "log")) {
        return true;
    }
    if (words[0] != "try") {
        return false;
    }
    Plan p;
    p.lift = true;
    for (size_t i = 1; i < words.size(); ++i) {
        char* end = nullptr;
        const long j = std::strtol(words[i].c_str(), &end, 10);
        if (!end || *end != '\0' || j < 0 || j >= static_cast<long>(kJoints) ||
            p.count >= static_cast<int>(kJoints)) {
            return false;
        }
        p.joints[p.count++] = static_cast<int>(j);
    }
    if (p.count == 0) {
        for (uint32_t j = 0; j < kJoints; ++j) {
            p.joints[p.count++] = static_cast<int>(j);
        }
        p.what = "lift j0 to j12 in turn by 15 cm, 3 s on and 3 s off";
    } else {
        p.what = "lift";
        for (int i = 0; i < p.count; ++i) {
            p.what += " j" + std::to_string(p.joints[i]);
        }
        p.what += " in turn by 15 cm, 3 s on and 3 s off";
    }
    *plan = p;
    return true;
}

struct Lift {
    int joint = -1;      // the joint of this cycle
    uint32_t cycle = 0;  // from 0
    bool on = false;     // in the 3 s on
};

// What a lift plan does `ms` after the rein was first seen on this ride.
inline Lift LiftAt(const Plan& plan, uint64_t ms) {
    Lift l;
    if (!plan.lift || plan.count <= 0) {
        return l;
    }
    l.cycle = static_cast<uint32_t>(ms / kCycleMs);
    l.joint = plan.joints[l.cycle % static_cast<uint32_t>(plan.count)];
    l.on = ms % kCycleMs < kOnMs;
    return l;
}

// A job is the ridden horse's rein: 13 joints, its world on the horse's.
inline bool IsRopeJob(uint32_t count, float apartCm) {
    return count == kJoints && apartCm <= kOnHorseCm;
}

inline float Apart(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                     (a[2] - b[2]) * (a[2] - b[2]));
}

// The index of the point of `points` (`n` of them, x y z every `stride` floats) nearest `p`,
// and its distance; -1 if none is finite.
inline int Nearest(const float* points, int stride, int n, const float p[3], float* cm) {
    int best = -1;
    float bestCm = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float d = Apart(points + static_cast<size_t>(i) * stride, p);
        if (std::isfinite(d) && (best < 0 || d < bestCm)) {
            best = i;
            bestCm = d;
        }
    }
    if (cm) {
        *cm = bestCm;
    }
    return best;
}

// The yaw (radians) of a world matrix's X axis about world Z.
inline float Yaw(const float m[16]) { return std::atan2(m[1], m[0]); }

inline float Wrap(float a) { return std::remainder(a, 6.28318530717959f); }

// A small parent table (a rope of a few joints): entry 0 is -1 or 0, every other one is -1
// (a root) or another joint. Valid with 1 to 4 roots and every parent in range; parents that
// come after their child are counted.
struct Parents {
    static constexpr int kMost = 64;
    bool valid = false;
    int count = 0;
    int roots = 0;
    int outOfOrder = 0;
    int32_t parent[kMost] = {};
};

inline Parents CheckParents(const int32_t* values, int count) {
    Parents p;
    if (!values || count < 2 || count > Parents::kMost) {
        return p;
    }
    p.count = count;
    for (int i = 0; i < count; ++i) {
        const int32_t v = values[i];
        p.parent[i] = v;
        if (v == -1 || (i == 0 && v == 0)) {
            ++p.roots;
            continue;
        }
        if (v < 0 || v >= count || v == i) {
            return p;
        }
        if (v > i) {
            ++p.outOfOrder;
        }
    }
    p.valid = p.roots >= 1 && p.roots <= 4;
    return p;
}

inline std::string ParentsText(const Parents& p) {
    std::string s;
    for (int i = 0; i < p.count; ++i) {
        s += (i ? "," : "") + std::to_string(p.parent[i]);
    }
    return s;
}

// The order the hero (Jin), the ridden horse and the rein are posed in, for kOrderMs after a
// mount, with the eye each image was for and its time.
enum class Who : uint8_t { Hero, Horse, Rein };

inline const char* WhoName(Who w) {
    return w == Who::Hero ? "hero" : w == Who::Horse ? "horse" : "rein";
}

class Order {
public:
    static constexpr int kKept = 36;  // the first ones, written out in the log

    void Start(uint64_t nowMs) {
        *this = Order{};
        start_ = nowMs;
        started_ = true;
    }
    bool Recording(uint64_t nowMs) const {
        return started_ && !finished_ && nowMs - start_ < kOrderMs;
    }
    // `ms`: since the start, finer than the tick (QPC).
    void Add(Who who, bool right, double ms) {
        const int w = static_cast<int>(who);
        ++counts_[w][right ? 1 : 0];
        if (who == Who::Rein) {
            if (lastEye_[0] == static_cast<int>(right)) {
                ++reinAfterHero_;
            }
            if (lastEye_[1] == static_cast<int>(right)) {
                ++reinAfterHorse_;
            }
        } else {
            lastEye_[who == Who::Hero ? 0 : 1] = right ? 1 : 0;
        }
        if (kept_ < kKept) {
            entries_[kept_++] = Entry{who, right, ms};
        }
    }
    // True once, when the recording is over (it was started and kOrderMs passed).
    bool Finish(uint64_t nowMs) {
        if (!started_ || finished_ || nowMs - start_ < kOrderMs) {
            return false;
        }
        finished_ = true;
        return true;
    }
    int count(Who who, bool right) const { return counts_[static_cast<int>(who)][right ? 1 : 0]; }
    int kept() const { return kept_; }
    int reinAfterHero() const { return reinAfterHero_; }
    int reinAfterHorse() const { return reinAfterHorse_; }

    // "hero L 0.0, horse L 0.4, rein L 0.6, ..." for kept entries [from, from + n).
    std::string Sequence(int from, int n) const {
        std::string s;
        char piece[48];
        for (int i = from; i < from + n && i < kept_; ++i) {
            std::snprintf(piece, sizeof(piece), "%s%s %c %.1f", i > from ? ", " : "",
                          WhoName(entries_[i].who), entries_[i].right ? 'R' : 'L',
                          entries_[i].ms);
            s += piece;
        }
        return s;
    }

    // Whether the rein is posed once per eye, once a frame, or not at all.
    std::string Verdict() const {
        const int l = count(Who::Rein, false), r = count(Who::Rein, true);
        const int hr = count(Who::Hero, true);
        if (l + r == 0) {
            return "the rein was not posed";
        }
        if (hr > 0 && r == 0) {
            return "the rein is posed once a frame (the left eye's image only)";
        }
        if (hr > 0 && l > 0 && r > 0) {
            const int most = l > r ? l : r;
            const int diff = l > r ? l - r : r - l;
            if (diff * 10 <= most || diff <= 2) {
                return "the rein is posed once per eye";
            }
            return "the rein is posed in both eyes, unevenly";
        }
        return "no right-eye image was seen (mono?)";
    }

private:
    struct Entry {
        Who who = Who::Hero;
        bool right = false;
        double ms = 0.0;
    };
    Entry entries_[kKept] = {};
    int kept_ = 0;
    int counts_[3][2] = {};
    int lastEye_[2] = {-1, -1};  // the eye of the last hero and horse image
    int reinAfterHero_ = 0;      // rein images whose last hero image was of the same eye
    int reinAfterHorse_ = 0;
    uint64_t start_ = 0;
    bool started_ = false;
    bool finished_ = false;
};

// The model-space move that lifts a joint `cm` straight up in the world, for a job whose world
// matrix is `world` (rows: X, Y, Z axes, then the position). For a rigid world this is the
// world's up in its own axes.
inline void UpInModel(const float world[16], float cm, float out[3]) {
    for (int i = 0; i < 3; ++i) {
        const float* axis = world + i * 4;
        const float len2 = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
        out[i] = len2 > 1.0e-8f ? cm * axis[2] / len2 : 0.0f;
    }
}

}  // namespace tsv::reinrope
