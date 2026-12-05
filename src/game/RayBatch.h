#pragma once

// A swing image's rays, cast on a thread where the game casts its own (GroundRay.h).
//
// Bout 163: the camera update's thread can go a minute or more without a ray of the game's,
// and until it has one the mod may not cast there (the ray function uses its thread's own
// temporary memory). Real hits then saw no swing at all. So the camera update posts the rays
// of an image here, a hook at the start of the game's ray function (on a thread that has cast
// before) casts them, and the camera update takes the answers an image or so later. Every
// ray is cast, the blade's and the breakable props' (RealHit.cpp decides which hit counts, in
// order, as it does with its own rays). No game code here, so it can be tested on its own
// (ray_batch_selftest).

#include <atomic>
#include <cstdint>
#include <mutex>

namespace tsv::raybatch {

inline constexpr int kRays = 64;   // at least swing::kMostRays (RealHit.cpp checks)
inline constexpr int kSlots = 4;   // images in flight; the oldest goes first

struct Ask {
    uint32_t id = 0;
    int count = 0;
    float from[kRays][3] = {};
    float to[kRays][3] = {};
    bool use[kRays] = {};  // false: too slow there to touch anything, not cast
    uintptr_t ignore = 0;  // what leaves Jin out
    bool props = false;    // also breakable props (prop_hits.txt)
};

template <class Hit>
struct Answer {
    uint32_t id = 0;
    int count = 0;
    bool hit[kRays] = {};
    Hit blade[kRays] = {};
    uintptr_t prop[kRays] = {};  // 0: none
    Hit propHit[kRays] = {};
    int propType[kRays] = {};
};

// Casts every used ray of `ask`. castBlade(from, to, ignore, Hit*) -> bool, and
// castProp(from, to, ignore, Hit*, int* type) -> uintptr_t (0: none).
template <class Hit, class CastBlade, class CastProp>
void Cast(const Ask& ask, Answer<Hit>* out, CastBlade castBlade, CastProp castProp) {
    out->id = ask.id;
    out->count = ask.count < 0 ? 0 : ask.count > kRays ? kRays : ask.count;
    for (int i = 0; i < out->count; ++i) {
        out->hit[i] = false;
        out->prop[i] = 0;
        out->propType[i] = -1;
        if (!ask.use[i]) {
            continue;
        }
        out->hit[i] = castBlade(ask.from[i], ask.to[i], ask.ignore, &out->blade[i]);
        if (ask.props) {
            out->prop[i] =
                castProp(ask.from[i], ask.to[i], ask.ignore, &out->propHit[i], &out->propType[i]);
        }
    }
}

// The questions and answers, from any thread. Posting to a full box drops its oldest
// question; an answer nobody takes is dropped when kSlots newer ones come.
template <class Hit>
class Box {
public:
    void Post(const Ask& ask) {
        std::lock_guard lock(mutex_);
        if (asked_ == kSlots) {
            for (int i = 1; i < kSlots; ++i) {
                asks_[i - 1] = asks_[i];
            }
            --asked_;
            ++dropped_;
        }
        asks_[asked_++] = ask;
        waiting_.store(asked_, std::memory_order_release);
    }

    // Cheap, for the hook on every ray of the game's.
    bool Waiting() const { return waiting_.load(std::memory_order_acquire) > 0; }

    // The oldest question, for one caster only.
    bool Claim(Ask* out) {
        std::lock_guard lock(mutex_);
        if (asked_ == 0) {
            return false;
        }
        *out = asks_[0];
        for (int i = 1; i < asked_; ++i) {
            asks_[i - 1] = asks_[i];
        }
        --asked_;
        waiting_.store(asked_, std::memory_order_release);
        return true;
    }

    void Give(const Answer<Hit>& answer) {
        std::lock_guard lock(mutex_);
        int slot = 0;
        for (int i = 0; i < kSlots; ++i) {
            if (!full_[i]) {
                slot = i;
                break;
            }
            if (answers_[i].id - answers_[slot].id > 0x80000000u) {
                slot = i;  // the oldest (ids wrap)
            }
        }
        answers_[slot] = answer;
        full_[slot] = true;
    }

    // Each answer once.
    bool Take(uint32_t id, Answer<Hit>* out) {
        std::lock_guard lock(mutex_);
        for (int i = 0; i < kSlots; ++i) {
            if (full_[i] && answers_[i].id == id) {
                *out = answers_[i];
                full_[i] = false;
                return true;
            }
        }
        return false;
    }

    void Clear() {
        std::lock_guard lock(mutex_);
        asked_ = 0;
        waiting_.store(0, std::memory_order_release);
        for (bool& f : full_) {
            f = false;
        }
    }

    unsigned dropped() const {
        std::lock_guard lock(mutex_);
        return dropped_;
    }

private:
    mutable std::mutex mutex_;
    Ask asks_[kSlots];
    int asked_ = 0;
    std::atomic<int> waiting_{0};
    Answer<Hit> answers_[kSlots];
    bool full_[kSlots] = {};
    unsigned dropped_ = 0;
};

// What the camera update keeps of an image whose rays it posted: the places they were made
// from, to judge the hits when the answer comes. `Points` is swing::kPoints.
template <int Points>
struct Posted {
    uint32_t id = 0;
    uint32_t swing = 0;  // the swing it was for
    int count = 0;
    int point[kRays] = {};
    float last[Points][3] = {};
    float world[Points][3] = {};
};

// The camera's side: what it posted, oldest first. Answers for others are not wanted.
template <int Points>
class Pending {
public:
    Posted<Points>* Add(uint32_t id) {
        if (count_ == kSlots) {
            for (int i = 1; i < kSlots; ++i) {
                posted_[i - 1] = posted_[i];
            }
            --count_;
        }
        Posted<Points>& p = posted_[count_++];
        p = Posted<Points>();
        p.id = id;
        return &p;
    }
    int count() const { return count_; }
    Posted<Points>& at(int i) { return posted_[i]; }
    void Remove(int i) {
        for (int k = i + 1; k < count_; ++k) {
            posted_[k - 1] = posted_[k];
        }
        --count_;
    }
    void Clear() { count_ = 0; }

private:
    Posted<Points> posted_[kSlots];
    int count_ = 0;
};

}  // namespace tsv::raybatch
