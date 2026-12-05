#pragma once

// The rein attach probe (rein_attach_probe.txt, 2026-12-04, after bouts 141 to 143): what
// holds the hand end of the rein that is seen in Jin's palm, and what the game changes when
// he gets off, when the reins rest on the horse's neck.
//
// What the exe says (static, build v1053.9.1110.1020; docs/REINS-STATUS.md "Rein attach
// probe"): the game has a flags enum of horse tack parts that a rider drives, LBridle 0x1,
// RBridle 0x2, LStirrupBar 0x4, RStirrupBar 0x8, LRein 0x10, RRein 0x20, LStirrup 0x40,
// RStirrup 0x80, AllRiderDriven 0xFF, Generic1 to 8 0x100 to 0x8000, All 0xFFFF, and an
// animation event "HorseTackDrivenByRider" (number 55 of the 59 event types). Where those
// are kept at run time is not known: this probe looks for it live.
//
// The file:
//   (empty) or "log": logs only, every second while riding or near his last horse.
//   "try lift <joint> ...": lifts those joints of Jin 25 cm, 4 s on and 4 s off.
//   "try job <joints>": lifts every joint of the skeleton job with that many joints near
//       the horse (not the horse's, not Jin's), 4 s on and 4 s off.
//   "try <base> <path> <u8|u16|u32|f32> <value>": writes one field, 4 s on and 4 s off, and
//       puts back what was there. <base> is horse, jin, jin.thing<N> or horse.thing<N> (the
//       Nth of the things he or the horse carries, as logged). <path> is hex offsets joined
//       by '>': every one but the last is a pointer to follow, e.g. 0x9C8>0x40.
//
// No game code here: tested in tests/rein_attach_probe_selftest.cpp. CameraProbe.cpp reads
// and writes the game (ReinAttach*).

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace tsv::reinattach {

enum class Mode { Log, LiftJin, LiftJob, Field };
enum class Base { Horse, Jin, JinThing, HorseThing };
enum class Kind { U8, U16, U32, F32 };

struct Plan {
    Mode mode = Mode::Log;
    static constexpr int kMaxJoints = 16;
    int joints[kMaxJoints] = {};  // LiftJin
    int jointCount = 0;
    uint32_t jobJoints = 0;  // LiftJob: the job's joint count
    Base base = Base::Horse;  // Field
    int thing = 0;            // for JinThing and HorseThing
    static constexpr int kMaxHops = 4;
    uint32_t path[kMaxHops + 1] = {};
    int steps = 0;  // offsets in path; all but the last are pointers to follow
    Kind kind = Kind::U32;
    double value = 0.0;
    std::string what;  // for the log
};

constexpr float kLiftCm = 25.0f;
constexpr uint64_t kOnMs = 4000;
constexpr uint64_t kCycleMs = 8000;

// Whether a try is on, `ms` after the probe started: 4 s on, then 4 s off.
inline bool TryOn(uint64_t ms) { return ms % kCycleMs < kOnMs; }

inline std::string Lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

inline bool ParseNumber(const std::string& s, uint32_t* out) {
    if (s.empty()) {
        return false;
    }
    char* end = nullptr;
    const unsigned long v = std::strtoul(s.c_str(), &end, 0);
    if (!end || *end != '\0' || v > 0xFFFFFFFFul) {
        return false;
    }
    *out = static_cast<uint32_t>(v);
    return true;
}

// The text of rein_attach_probe.txt. False (and the plan is Log) for anything not understood.
inline bool Parse(const std::string& text, Plan* plan) {
    *plan = Plan{};
    std::istringstream in(Lower(text));
    std::vector<std::string> words;
    for (std::string w; in >> w;) {
        words.push_back(w);
    }
    if (words.empty() || (words.size() == 1 && words[0] == "log")) {
        plan->what = "log only";
        return true;
    }
    if (words[0] != "try" || words.size() < 3) {
        return false;
    }
    if (words[1] == "lift") {
        for (size_t i = 2; i < words.size() && plan->jointCount < Plan::kMaxJoints; ++i) {
            uint32_t j = 0;
            if (!ParseNumber(words[i], &j) || j >= 655) {
                *plan = Plan{};
                return false;
            }
            plan->joints[plan->jointCount++] = static_cast<int>(j);
        }
        plan->mode = Mode::LiftJin;
        plan->what = "lift Jin's joints";
        for (int i = 0; i < plan->jointCount; ++i) {
            plan->what += " " + std::to_string(plan->joints[i]);
        }
        plan->what += " by 25 cm";
        return true;
    }
    if (words[1] == "job") {
        uint32_t n = 0;
        if (words.size() != 3 || !ParseNumber(words[2], &n) || n < 1 || n > 512) {
            return false;
        }
        plan->mode = Mode::LiftJob;
        plan->jobJoints = n;
        plan->what = "lift the job of " + std::to_string(n) + " joints near the horse by 25 cm";
        return true;
    }
    if (words.size() != 5) {
        return false;
    }
    const std::string& base = words[1];
    if (base == "horse") {
        plan->base = Base::Horse;
    } else if (base == "jin") {
        plan->base = Base::Jin;
    } else if (base.rfind("jin.thing", 0) == 0 || base.rfind("horse.thing", 0) == 0) {
        const bool jin = base[0] == 'j';
        uint32_t n = 0;
        if (!ParseNumber(base.substr(jin ? 9 : 11), &n) || n > 63) {
            return false;
        }
        plan->base = jin ? Base::JinThing : Base::HorseThing;
        plan->thing = static_cast<int>(n);
    } else {
        return false;
    }
    std::string step;
    std::istringstream path(words[2]);
    while (std::getline(path, step, '>')) {
        uint32_t off = 0;
        if (plan->steps > Plan::kMaxHops || !ParseNumber(step, &off) || off > 0x100000) {
            *plan = Plan{};
            return false;
        }
        plan->path[plan->steps++] = off;
    }
    if (plan->steps < 1) {
        *plan = Plan{};
        return false;
    }
    const std::string& kind = words[3];
    plan->kind = kind == "u8"    ? Kind::U8
                 : kind == "u16" ? Kind::U16
                 : kind == "u32" ? Kind::U32
                 : kind == "f32" ? Kind::F32
                                 : static_cast<Kind>(-1);
    if (static_cast<int>(plan->kind) < 0) {
        *plan = Plan{};
        return false;
    }
    char* end = nullptr;
    plan->value = std::strtod(words[4].c_str(), &end);
    if (!end || *end != '\0') {
        // hex values (0xFF) for the integer kinds
        uint32_t v = 0;
        if (plan->kind == Kind::F32 || !ParseNumber(words[4], &v)) {
            *plan = Plan{};
            return false;
        }
        plan->value = v;
    }
    plan->mode = Mode::Field;
    plan->what = "write " + words[1] + " " + words[2] + " " + kind + " = " + words[4];
    return true;
}

inline size_t KindSize(Kind kind) {
    return kind == Kind::U8 ? 1 : kind == Kind::U16 ? 2 : 4;
}

// The bytes a Field plan writes (little endian), in `out` (4 bytes).
inline size_t Encode(const Plan& plan, uint8_t out[4]) {
    std::memset(out, 0, 4);
    if (plan.kind == Kind::F32) {
        const float f = static_cast<float>(plan.value);
        std::memcpy(out, &f, 4);
        return 4;
    }
    const uint32_t v = static_cast<uint32_t>(static_cast<int64_t>(plan.value));
    std::memcpy(out, &v, 4);
    return KindSize(plan.kind);
}

// The 8-byte fields of one block that keep one value while riding and another one on foot.
// Each sample says which state it is; a field that changes within a state is dropped for
// good (positions, timers). Report() lists the rest once both states have `kEnough` samples.
class FieldDiff {
public:
    static constexpr int kEnough = 3;

    explicit FieldDiff(size_t words = 0) { Resize(words); }

    void Resize(size_t words) {
        for (State& s : state_) {
            s.value.assign(words, 0);
            s.samples = 0;
        }
        moving_.assign(words, 0);
    }

    size_t words() const { return moving_.size(); }

    void Sample(const uint64_t* words, size_t count, bool riding) {
        if (count != moving_.size()) {
            return;
        }
        State& s = state_[riding ? 1 : 0];
        for (size_t i = 0; i < count; ++i) {
            if (s.samples > 0 && s.value[i] != words[i]) {
                moving_[i] = 1;
            }
            s.value[i] = words[i];
        }
        ++s.samples;
    }

    bool Ready() const { return state_[0].samples >= kEnough && state_[1].samples >= kEnough; }

    struct Entry {
        uint32_t offset;
        uint64_t riding;
        uint64_t foot;
    };

    std::vector<Entry> Report() const {
        std::vector<Entry> out;
        if (!Ready()) {
            return out;
        }
        for (size_t i = 0; i < moving_.size(); ++i) {
            if (!moving_[i] && state_[1].value[i] != state_[0].value[i]) {
                out.push_back(Entry{static_cast<uint32_t>(i * 8), state_[1].value[i],
                                    state_[0].value[i]});
            }
        }
        return out;
    }

private:
    struct State {
        std::vector<uint64_t> value;
        int samples = 0;
    };
    State state_[2];  // 0 on foot, 1 riding
    std::vector<uint8_t> moving_;
};

// A value that looks like one of the tack masks (LRein, RRein, both, AllRiderDriven, All) in
// any of its 2-byte lanes: worth a look in the diff.
inline bool TackLike(uint64_t v) {
    for (int lane = 0; lane < 4; ++lane) {
        const uint32_t x = static_cast<uint32_t>((v >> (lane * 16)) & 0xFFFF);
        if (x == 0x10 || x == 0x20 || x == 0x30 || x == 0xFF || x == 0xFFFF) {
            return true;
        }
    }
    return false;
}

}  // namespace tsv::reinattach
