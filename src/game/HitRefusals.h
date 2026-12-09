#pragma once

// The real hits refused, counted by reason and said once every kEveryMs (RealHit.cpp). Bout 237
// (2026-12-08): "either I'm doing no damage or the enemies have infinite health"; the refusals'
// own lines are said at most twice a second each, so how many swings each reason took was not
// in the log. No game or Windows code here (swing_selftest).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace tsv::hitrefusals {

inline constexpr uint64_t kEveryMs = 10000;
inline constexpr int kReasons = 16;  // more different reasons than this count as "other"

class Tally {
public:
    // One refusal for `why` (a string that lives on: the reasons are literals).
    void Add(const char* why) {
        if (!why) why = "?";
        ++total_;
        for (int i = 0; i < used_; ++i) {
            if (std::strcmp(why_[i], why) == 0) {
                ++count_[i];
                return;
            }
        }
        if (used_ < kReasons) {
            why_[used_] = why;
            count_[used_++] = 1;
            return;
        }
        ++other_;
    }

    // Whether the summary is due at `now` (ms): kEveryMs since the last one, and something to say.
    // The first call starts the clock.
    bool Due(uint64_t now) {
        if (!started_) {
            started_ = true;
            since_ = now;
            return false;
        }
        return total_ > 0 && now - since_ >= kEveryMs;
    }

    // "only a flick 5, Jin guarded just now, against him 3, other 1", the most first.
    void Format(char* out, size_t size) const {
        if (!out || size == 0) return;
        out[0] = '\0';
        size_t at = 0;
        bool said[kReasons] = {};
        for (int n = 0; n < used_; ++n) {
            int best = -1;
            for (int i = 0; i < used_; ++i) {
                if (!said[i] && (best < 0 || count_[i] > count_[best])) best = i;
            }
            said[best] = true;
            const int w = std::snprintf(out + at, size - at, "%s%s %d", at ? ", " : "", why_[best],
                                        count_[best]);
            if (w < 0 || static_cast<size_t>(w) >= size - at) return;
            at += static_cast<size_t>(w);
        }
        if (other_ > 0) {
            std::snprintf(out + at, size - at, "%sother %d", at ? ", " : "", other_);
        }
    }

    // After the summary: counting starts again at `now`.
    void Clear(uint64_t now) {
        used_ = total_ = other_ = 0;
        since_ = now;
    }

    int total() const { return total_; }
    int count(const char* why) const {
        for (int i = 0; i < used_; ++i) {
            if (std::strcmp(why_[i], why) == 0) return count_[i];
        }
        return 0;
    }

private:
    const char* why_[kReasons] = {};
    int count_[kReasons] = {};
    int used_ = 0;
    int total_ = 0;
    int other_ = 0;
    bool started_ = false;
    uint64_t since_ = 0;
};

}  // namespace tsv::hitrefusals
