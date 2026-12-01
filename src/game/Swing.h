#pragma once

// When the drawn blade is swung, and who that swing may still hit. No game code here, so it
// can be tested on its own (swing_selftest).
//
// Speeds are in Jin's own space: running, riding or turning with the blade held still is not
// a swing.

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tsv::swing {

inline constexpr int kPoints = 9;         // along the blade, the tip last
inline constexpr float kStart = 250.0f;   // cm/s at the tip: a swing starts
inline constexpr float kEnd = 120.0f;     // and ends, so that the next one can hit again
inline constexpr float kTouch = 150.0f;   // cm/s where it meets something: less is no hit
inline constexpr float kStill = 0.05f;    // s without a new place: it does not move
inline constexpr float kGap = 0.25f;      // s without any update: start again
inline constexpr float kFastest = 6000.0f;  // cm/s: more is a jump, and not a swing
inline constexpr float kFarthest = 120.0f;  // cm from one place to the next: also a jump
inline constexpr int kMostTargets = 8;    // for each swing

class Swing {
public:
    bool active() const { return active_; }
    uint32_t number() const { return number_; }  // a new one for each swing, from 1
    // How fast a point of the blade moves (cm/s).
    float speed(int point) const {
        return point >= 0 && point < kPoints ? speed_[point] : 0.0f;
    }

    // The blade's points in Jin's space (cm). The two images of a stereo pair can have the
    // same ones: that is not a stop. `dt` is since the last call.
    void Update(const float points[kPoints][3], float dt) {
        float sum = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            sum += points[i][0] + points[i][1] + points[i][2];
        }
        if (!std::isfinite(sum) || !(dt > 0.0f && dt <= kGap)) {
            Stop();
            if (std::isfinite(sum)) {
                Keep(points);
            }
            return;
        }
        since_ += dt;
        if (!known_) {
            Keep(points);
            return;
        }
        float moved[kPoints];
        float most = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            const float d[3] = {points[i][0] - last_[i][0], points[i][1] - last_[i][1],
                                points[i][2] - last_[i][2]};
            moved[i] = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            most = std::fmax(most, moved[i]);
        }
        if (most < 0.001f) {  // the same image again, or it does not move
            if (since_ > kStill) {
                std::memset(speed_, 0, sizeof(speed_));
                active_ = false;
            }
            return;
        }
        // After a pause, it has only moved since the last image or two.
        const float time = std::fmin(since_, kStill);
        if (most / time > kFastest || most > kFarthest) {
            Stop();
            Keep(points);
            return;
        }
        for (int i = 0; i < kPoints; ++i) {
            speed_[i] = moved[i] / time;
        }
        Keep(points);
        const float tip = speed_[kPoints - 1];
        if (!active_ && tip >= kStart) {
            active_ = true;
            targets_ = 0;
            ++number_;
        } else if (active_ && tip < kEnd) {
            active_ = false;
        }
    }

    // True once for each target in each swing, if `point` is fast enough there.
    bool Hit(uintptr_t target, int point) {
        if (!active_ || target == 0 || !(speed(point) >= kTouch)) {
            return false;
        }
        for (int i = 0; i < targets_; ++i) {
            if (target_[i] == target) {
                return false;
            }
        }
        if (targets_ >= kMostTargets) {
            return false;
        }
        target_[targets_++] = target;
        return true;
    }

    // Put away, dropped, or not known. The number goes on.
    void Stop() {
        known_ = false;
        active_ = false;
        since_ = 0.0f;
        targets_ = 0;
        std::memset(speed_, 0, sizeof(speed_));
    }

private:
    void Keep(const float points[kPoints][3]) {
        std::memcpy(last_, points, sizeof(last_));
        known_ = true;
        since_ = 0.0f;
    }

    bool known_ = false;
    bool active_ = false;
    uint32_t number_ = 0;
    float since_ = 0.0f;  // s since last_
    float last_[kPoints][3] = {};
    float speed_[kPoints] = {};
    uintptr_t target_[kMostTargets] = {};
    int targets_ = 0;
};

}  // namespace tsv::swing
