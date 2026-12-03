#pragma once

#include <cmath>

#include "game/CameraMath.h"

// The view in the game's own moves (GameMove.h: finishers, counters, dash strikes,
// executions). Outside them the eye hangs on Jin through HeadAnchor: his root exactly, and
// the head's offset from it smoothed over 0.25 s, so that walking does not bob. In a move
// the game throws his body about, and that smoothing left the view behind his head: in
// bout 19 he lunged about 3.4 m in a second and the view trailed him toward a stone
// lantern; after bout 21 the owner asked for the view to hook onto his head "much more
// responsively".
//
// So, in a move, the eye is his newest root plus the head's offset of his latest pose,
// each image, with nothing eased: the player's own head pose is added on top by the
// caller, as always, and the view turns only with the player. Into a move it slides onto
// the head in kIn; after it, kOut back to the smoothing, which goes on from where the
// view is, so nothing jumps either way.
//
// Each move also measures how far the view was from his head, and how far the old
// smoothing alone would have been, for one log line. Pure logic, tested in
// tests/move_view_selftest.cpp.
namespace tsv::moveview {

// One move's numbers, from its start to the end of the blend back.
struct Stats {
    float lag = 0.0f;     // cm, the view (before the player's head) from his head, at most
    float oldLag = 0.0f;  // cm, the same for the smoothing alone (as before this)
    float rootGap = 0.0f; // cm, his newest root from his latest pose's root, at most
    int images = 0;
    int lost = 0;         // images in which Jin could not be read (the view on the boom)
};

class MoveAnchor {
public:
    static constexpr float kIn = 0.06f;   // seconds onto his head when a move starts
    static constexpr float kOut = 0.35f;  // seconds back to the smoothing after it

    void Reset() {
        smooth_.Reset();
        old_.Reset();
        share_ = 0.0f;
        active_ = false;
        haveLast_ = false;
        counting_ = false;
        stats_ = Stats();
    }

    // Jin could not be read in this image: the caller places the view some other way. The
    // smoothing starts again when he is back, as it always did; the move goes on counting.
    void Lost(bool moving) {
        smooth_.Reset();
        old_.Reset();
        haveLast_ = false;
        if (!moving) {
            share_ = 0.0f;  // the view is elsewhere already
        }
        if (moving || counting_) {
            counting_ = true;
            ++stats_.lost;
        }
    }

    // Each image. `liveRoot` is his newest root, `root` and `head` are from his latest pose
    // (game cm). `moving`: one of the game's moves runs; `on`: the switch. `out` is where
    // the eye hangs before the player's own head pose is added. A gap of over 0.5 s starts
    // the smoothing again.
    void Update(const float liveRoot[3], const float root[3], const float head[3], float dt,
                bool moving, bool on, float out[3]) {
        const bool active = moving && on;
        const bool step = dt > 0.0f && dt <= 0.5f;
        if (!(dt <= 0.5f)) {  // a gap (menu, load): both start again on his head
            smooth_.Reset();
            old_.Reset();
        }
        if (active_ && !active && haveLast_) {
            smooth_.Seed(last_);  // the smoothing goes on from where the view is
        }
        active_ = active;
        float smooth[3], old[3];
        smooth_.Update(liveRoot, root, head, dt, smooth);
        old_.Update(liveRoot, root, head, dt, old);
        if (active) {
            share_ = step ? std::fmin(1.0f, share_ + dt / kIn) : 1.0f;
        } else if (share_ > 0.0f) {
            share_ = step ? std::fmax(0.0f, share_ - dt / kOut) : 0.0f;
        }
        const float s = share_ * share_ * (3.0f - 2.0f * share_);  // smoothstep
        float lag = 0.0f, oldLag = 0.0f, gap = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const float exact = liveRoot[i] + (head[i] - root[i]);
            out[i] = smooth[i] + (exact - smooth[i]) * s;
            last_[i] = out[i] - liveRoot[i];
            lag += (out[i] - head[i]) * (out[i] - head[i]);
            oldLag += (old[i] - head[i]) * (old[i] - head[i]);
            gap += (liveRoot[i] - root[i]) * (liveRoot[i] - root[i]);
        }
        haveLast_ = true;
        if (moving) {
            counting_ = true;
        }
        if (counting_) {
            stats_.lag = std::fmax(stats_.lag, std::sqrt(lag));
            stats_.oldLag = std::fmax(stats_.oldLag, std::sqrt(oldLag));
            stats_.rootGap = std::fmax(stats_.rootGap, std::sqrt(gap));
            ++stats_.images;
        }
    }

    // True once per move, when it is over and the view is back on the smoothing (or the
    // switch is off and the move is over); `out` then has its numbers.
    bool Finished(bool moving, Stats* out) {
        if (!counting_ || moving || share_ > 0.0f) {
            return false;
        }
        *out = stats_;
        stats_ = Stats();
        counting_ = false;
        return true;
    }

    // How much of the view is on his head now: 1 in a move, 0 outside one.
    float share() const { return share_; }

private:
    cameramath::HeadAnchor smooth_;  // the normal anchor
    cameramath::HeadAnchor old_;     // never seeded: the smoothing alone, for the log
    float share_ = 0.0f;
    bool active_ = false;
    float last_[3] = {0.0f, 0.0f, 0.0f};  // the view's offset from his newest root
    bool haveLast_ = false;
    bool counting_ = false;
    Stats stats_;
};

}  // namespace tsv::moveview
