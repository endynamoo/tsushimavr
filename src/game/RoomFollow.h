#pragma once

// Room scale: Jin is moved so he stays under the player. No game or Windows code here, so it
// can be tested on its own (room_follow_selftest).
//
// Two modes (room_scale.txt, docs/CAMERA-ANCHOR.md section 8):
//   - STRICT (the default), the Cyberpunk VR port's model (roomscale_move.rs, roomscale.rs
//     Movement with strict on): every update of the game, Jin is moved by all of what the
//     player's neck has moved since, so his neck stays under the player's. No dead zone, no
//     start or stop, no easing. A wall the game pushes him back from holds him; the player's
//     neck may then lead him by `lead` cm, and the view stops there (its excess is dropped from
//     the room, as the port's "consumed"), so stepping back moves the view at once.
//   - LEGACY: the follow of before (Follow below): it starts at an 8 cm step (35 for a lean),
//     eases him over, and stops 0.5 cm from the player.
//
// Everything is in the game's world (cm, Z up), and only X and Y are moved.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::roomfollow {

// room_scale.txt: there (the launcher's switch, on by default) turns room scale on. What it
// holds picks the mode, one word or "name value" a line, # comments:
//   strict        the default (also an empty file): his neck kept under the player's
//   legacy        the follow of before: steps from 8 cm, eased (also "strict 0")
//   lead 10       cm: how far the player's neck may lead him at a wall (4 to 30)
//   saddle 15 10 12  cm: the box the neck may lead in, in the saddle (SaddleLead.h reads it;
//                 ignored here)
struct Settings {
    bool strict = true;
    float lead = 10.0f;
};

inline Settings Parse(const std::string& text) {
    Settings s;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& c : line) {
            if (c == '=' || c == ':' || c == '\t' || c == '\r' || c == ',') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char name[32] = {};
        float value = 0.0f;
        const int got = std::sscanf(line.c_str(), "%31s %f", name, &value);
        if (got < 1) continue;
        if (!std::strcmp(name, "strict")) s.strict = got == 2 ? value != 0.0f : true;
        else if (!std::strcmp(name, "legacy")) s.strict = got == 2 ? value == 0.0f : false;
        else if (!std::strcmp(name, "lead") && got == 2 && std::isfinite(value)) s.lead = value;
    }
    s.lead = std::fmax(4.0f, std::fmin(30.0f, std::isfinite(s.lead) ? s.lead : 10.0f));
    return s;
}

inline constexpr float kStrictMostSpeed = 400.0f;  // cm/s: only a catch-up meets it
inline constexpr float kStrictLeast = 0.02f;       // cm: less is not moved
inline constexpr float kStrictLeave = 1.0f;        // cm toward the wall: under it, he is free
inline constexpr float kStrictRefused = 0.2f;      // cm pushed back (and half the move): a wall
inline constexpr float kStrictOwnMove = 1.5f;      // a game's move this many times ours is its own
inline constexpr float kStrictProbe = 0.3f;        // s between tries of a wall
inline constexpr float kStrictProbeStep = 0.5f;    // cm: a try

// The strict lead: the part (world X, Y) of the player's neck's lead `lean` past an ellipse in
// Jin's level frame (heading in radians, x forward): `forward` cm ahead, `back` behind,
// `side` to each side. Zero inside. The view is held at the ellipse, and this is dropped from
// the room so the player's neck does not drift further away from his.
inline void LeadExcess(const float lean[2], float heading, float forward, float back,
                       float side, float out[2]) {
    out[0] = out[1] = 0.0f;
    if (!std::isfinite(lean[0]) || !std::isfinite(lean[1]) || !std::isfinite(heading) ||
        !(forward > 0.0f) || !(back > 0.0f) || !(side > 0.0f)) {
        return;
    }
    const float c = std::cos(heading), s = std::sin(heading);
    const float x = lean[0] * c + lean[1] * s;    // ahead
    const float y = -lean[0] * s + lean[1] * c;   // to his left
    const float ax = x >= 0.0f ? forward : back;
    const float k = (x / ax) * (x / ax) + (y / side) * (y / side);
    if (!(k > 1.0f)) return;
    const float keep = 1.0f / std::sqrt(k);  // of the lean, onto the ellipse
    out[0] = lean[0] * (1.0f - keep);
    out[1] = lean[1] * (1.0f - keep);
}

// The head-to-body lag for the log: up to kLagSamples values of a second, their median and
// largest.
inline constexpr int kLagSamples = 512;
class LagStats {
public:
    void Add(float cm) {
        if (!std::isfinite(cm)) return;
        if (count_ < kLagSamples) values_[count_++] = cm;
        most_ = std::fmax(most_, cm);
        ++seen_;
    }
    int seen() const { return seen_; }
    float most() const { return seen_ ? most_ : 0.0f; }
    float Median() {
        if (count_ == 0) return 0.0f;
        const int mid = count_ / 2;
        std::nth_element(values_, values_ + mid, values_ + count_);
        const float high = values_[mid];
        if (count_ % 2) return high;
        const float low = *std::max_element(values_, values_ + mid);
        return 0.5f * (low + high);
    }
    void Reset() {
        count_ = seen_ = 0;
        most_ = 0.0f;
    }

private:
    float values_[kLagSamples] = {};
    int count_ = 0;
    int seen_ = 0;
    float most_ = 0.0f;
};

inline constexpr float kStart = 8.0f;        // cm: a step this far makes him follow
inline constexpr float kLeanStart = 35.0f;   // the same when it looks like a lean
inline constexpr float kLeanDrop = 3.0f;     // the neck goes down this far, or it is not one
inline constexpr float kStop = 0.5f;         // and he stops when he is this near
inline constexpr float kTorso = 55.0f;       // hips to neck: how far a lean lowers the neck
inline constexpr float kRate = 14.0f;        // of the distance left, each second
inline constexpr float kMostSpeed = 400.0f;  // cm/s
inline constexpr float kMostStep = 5.0f;     // cm for one of the game's updates
inline constexpr float kMostGap = 0.1f;      // s: longer is a pause or a load
inline constexpr float kJump = 50.0f;        // cm in one update: a teleport

// How far the neck goes down when it leans this far.
inline float LeanDrop(float distance) {
    const float d = std::fmin(distance, kTorso);
    return kTorso - std::sqrt(kTorso * kTorso - d * d);
}

// Decides when he follows. `offset` is where the player's neck is from where it is over
// Jin, with its height. Looking around does not move the neck.
class Follow {
public:
    bool following() const { return following_; }

    // Returns what is left to move, or zero.
    void Update(const float offset[3], bool allowed, float out[2]) {
        out[0] = out[1] = 0.0f;
        const float size = std::hypot(offset[0], offset[1]);
        if (!allowed || !std::isfinite(size) || !std::isfinite(offset[2])) {
            following_ = false;
            return;
        }
        // A small lean hardly lowers the neck, and neither does a step, so only a clear
        // drop is a lean.
        const bool lean = size < kLeanStart &&
                          -offset[2] > std::fmax(kLeanDrop, 0.5f * LeanDrop(size));
        if (following_) {
            following_ = size > kStop;
        } else {
            following_ = size > (lean ? kLeanStart : kStart);
        }
        if (following_) {
            out[0] = offset[0];
            out[1] = offset[1];
        }
    }

private:
    bool following_ = false;
};

// Moves him a little in each of the game's updates, and measures what the game undoes.
class Mover {
public:
    const double* total() const { return total_; }  // how far it has really moved him
    bool blocked() const { return blocked_; }
    float added() const { return addedAll_; }       // cm, ever
    float pushed() const { return pushedAll_; }     // cm of that the game took back

    // `now` is his position, and `next` where the game moves him to. `left` is what is
    // left to move, or zero. Returns what to add to `next`.
    void Update(const float now[2], const float next[2], const float left[2], float dt,
                float out[2]) {
        out[0] = out[1] = 0.0f;
        const float game[2] = {next[0] - now[0], next[1] - now[1]};
        const float size = std::hypot(left[0], left[1]);
        if (!(dt > 0.0f && dt <= kMostGap) || !std::isfinite(size) ||
            !(std::hypot(game[0], game[1]) < kJump)) {
            last_[0] = last_[1] = 0.0f;
            return;
        }
        // The game answers the last step in this update. Against it is a push back.
        const float step = std::hypot(last_[0], last_[1]);
        if (step > 0.0f) {
            const float way[2] = {last_[0] / step, last_[1] / step};
            const float back = std::fmax(
                0.0f, std::fmin(step, -(game[0] * way[0] + game[1] * way[1])));
            total_[0] -= way[0] * back;
            total_[1] -= way[1] * back;
            pushedAll_ += back;
            // Recent shares, over about a quarter of a second.
            const float keep = std::exp(-dt / 0.25f);
            recentAdded_ = recentAdded_ * keep + step;
            recentPushed_ = recentPushed_ * keep + back;
            if (recentAdded_ > 3.0f && recentPushed_ > 0.6f * recentAdded_ && !blocked_) {
                blocked_ = true;
                blockedWay_[0] = way[0];
                blockedWay_[1] = way[1];
            }
        }
        last_[0] = last_[1] = 0.0f;
        if (!(size > 0.01f)) {
            blocked_ = false;  // the player came back
            recentAdded_ = recentPushed_ = 0.0f;
            return;
        }
        if (blocked_) {
            if ((left[0] * blockedWay_[0] + left[1] * blockedWay_[1]) > 0.7f * size) {
                return;  // still toward the wall
            }
            blocked_ = false;
            recentAdded_ = recentPushed_ = 0.0f;
        }
        const float speed = std::fmin(kMostSpeed, size * kRate);
        const float move = std::min({speed * dt, kMostStep, size});
        for (int i = 0; i < 2; ++i) {
            out[i] = last_[i] = left[i] / size * move;
            total_[i] += last_[i];
        }
        addedAll_ += move;
    }

    // Strict (room_scale.txt, the default). `ask` is the player's neck from where it is over
    // Jin (world X, Y, cm) as the camera last measured it, with `askTotal` the total() that
    // measurement had already taken in; `fresh` false when it is old. What has been moved since
    // is taken off, and the rest is moved now: all of it, up to kStrictMostSpeed (a catch-up
    // after a pause). Each ask is moved once, however many updates the game runs per image.
    //
    // Walls. Our move is added after the game has checked his step, so the game answers it in
    // the next update: it pushes him out of the wall, along the wall's normal. What of its own
    // step is against our last move (and no bigger than it) is that push back: taken off the
    // total, and at once a wall (or a second one, a corner). The part of a move toward a wall is
    // left out (he slides along it) until the player's neck comes back within kStrictLeave cm
    // of his or turns away from it; and every kStrictProbe s a small step tries it again, so a
    // wall that is gone (or was not one) lets go. A game's move much bigger than ours (a hit,
    // a stagger) is the game's own, not a wall.
    //
    // `stick`: the game moves him itself (the move stick). Its own step is then expected to go
    // on as in the last update (at 60 to 160 updates a second it changes by well under a mm),
    // and only what differs from that is an answer to our move.
    void UpdateStrict(const float now[2], const float next[2], const float ask[2],
                      const double askTotal[2], bool fresh, bool stick, float dt, float out[2]) {
        out[0] = out[1] = 0.0f;
        const float game[2] = {next[0] - now[0], next[1] - now[1]};
        const bool usable = dt > 0.0f && dt <= kMostGap && std::isfinite(game[0]) &&
                            std::isfinite(game[1]) && std::hypot(game[0], game[1]) < kJump;
        if (!usable) {
            last_[0] = last_[1] = 0.0f;
            gameKnown_ = false;
            probing_ = false;
            return;
        }
        float expected[2] = {0.0f, 0.0f};
        if (stick && gameKnown_ && lastDt_ > 0.0f) {
            const float k = std::fmin(2.0f, dt / lastDt_);
            expected[0] = lastGame_[0] * k;
            expected[1] = lastGame_[1] * k;
        }
        const float step = std::hypot(last_[0], last_[1]);
        if (step > 0.0f) {
            float push[2] = {game[0] - expected[0], game[1] - expected[1]};
            float back = std::hypot(push[0], push[1]);
            const bool answer = push[0] * last_[0] + push[1] * last_[1] < 0.0f &&
                                back <= kStrictOwnMove * step + 0.1f;
            if (!answer) {
                back = 0.0f;
            } else if (back > step) {
                push[0] *= step / back;
                push[1] *= step / back;
                back = step;
            }
            if (probing_) {
                // The probe: pushed back out along the wall's normal, or not.
                const float outward = -(push[0] * blockedWay_[0] + push[1] * blockedWay_[1]);
                if (!(back > 0.0f) || outward < 0.5f * probeStep_) {
                    blocked_ = corner_ = false;  // the wall is gone, or never was one
                }
                probing_ = false;
            }
            if (back > 0.0f) {
                total_[0] += push[0];
                total_[1] += push[1];
                pushedAll_ += back;
            }
            if (back >= kStrictRefused && back >= 0.5f * step) {
                const float way[2] = {-push[0] / back, -push[1] / back};  // into the wall
                if (!blocked_) {
                    blocked_ = true;
                    ++blocks_;
                    blockedWay_[0] = way[0];
                    blockedWay_[1] = way[1];
                    probeTime_ = 0.0f;
                } else if (way[0] * blockedWay_[0] + way[1] * blockedWay_[1] >= 0.7f) {
                    blockedWay_[0] = way[0];  // the same wall: its newest normal
                    blockedWay_[1] = way[1];
                    probeTime_ = 0.0f;
                } else if (!corner_) {
                    corner_ = true;  // sliding along the wall, into another one
                    ++blocks_;
                    cornerWay_[0] = way[0];
                    cornerWay_[1] = way[1];
                } else {
                    cornerWay_[0] = way[0];
                    cornerWay_[1] = way[1];
                }
            }
        } else {
            probing_ = false;
        }
        // The game's own step, for the next update's expectation.
        lastGame_[0] = game[0];
        lastGame_[1] = game[1];
        lastDt_ = dt;
        gameKnown_ = true;
        last_[0] = last_[1] = 0.0f;
        if (!fresh || !std::isfinite(ask[0]) || !std::isfinite(ask[1]) ||
            !std::isfinite(askTotal[0]) || !std::isfinite(askTotal[1])) {
            return;
        }
        float left[2] = {static_cast<float>(ask[0] - (total_[0] - askTotal[0])),
                         static_cast<float>(ask[1] - (total_[1] - askTotal[1]))};
        // Away from a wall frees it: the player came back, or turned away from it (in a corner,
        // what goes into the other wall does not count).
        const auto freed = [&](const float way[2], bool other, const float otherWay[2]) {
            float rest[2] = {left[0], left[1]};
            const float into = other ? rest[0] * otherWay[0] + rest[1] * otherWay[1] : 0.0f;
            if (into > 0.0f) {
                rest[0] -= otherWay[0] * into;
                rest[1] -= otherWay[1] * into;
            }
            const float toward = rest[0] * way[0] + rest[1] * way[1];
            return toward < kStrictLeave || toward < 0.5f * std::hypot(rest[0], rest[1]);
        };
        if (corner_ && freed(cornerWay_, blocked_, blockedWay_)) {
            corner_ = false;
        }
        if (blocked_) {
            if (freed(blockedWay_, corner_, cornerWay_)) {
                blocked_ = corner_;  // the corner's other wall, if any, is the wall now
                if (corner_) {
                    blockedWay_[0] = cornerWay_[0];
                    blockedWay_[1] = cornerWay_[1];
                }
                corner_ = false;
                probeTime_ = 0.0f;
            }
        }
        if (blocked_) {
            const float toward = left[0] * blockedWay_[0] + left[1] * blockedWay_[1];
            float probe = 0.0f;
            probeTime_ += dt;
            if (probeTime_ >= kStrictProbe && toward > 0.0f && !corner_) {
                probe = std::fmin(toward, kStrictProbeStep);
                probeStep_ = probe;
                probing_ = true;
                probeTime_ = 0.0f;
            }
            if (toward > probe) {
                left[0] -= blockedWay_[0] * (toward - probe);  // along the wall only
                left[1] -= blockedWay_[1] * (toward - probe);
            }
            if (corner_ && left[0] * cornerWay_[0] + left[1] * cornerWay_[1] > 0.0f) {
                left[0] = left[1] = 0.0f;  // along the first wall is into the second
            }
        }
        const float size = std::hypot(left[0], left[1]);
        if (!(size > kStrictLeast)) {
            probing_ = false;
            return;
        }
        const float move = std::fmin(size, kStrictMostSpeed * dt);
        for (int i = 0; i < 2; ++i) {
            out[i] = last_[i] = left[i] / size * move;
            total_[i] += last_[i];
        }
        addedAll_ += move;
    }

    const float* blockedWay() const { return blockedWay_; }
    unsigned blocks() const { return blocks_; }  // walls met, ever

private:
    float lastGame_[2] = {};
    float lastDt_ = 0.0f;
    bool gameKnown_ = false;
    unsigned blocks_ = 0;
    bool corner_ = false;  // strict: a second wall, met sliding along the first
    float cornerWay_[2] = {};
    bool probing_ = false;  // strict: the last move tried the wall
    float probeStep_ = 0.0f;
    float probeTime_ = 0.0f;
    double total_[2] = {};
    float last_[2] = {};
    float recentAdded_ = 0.0f;
    float recentPushed_ = 0.0f;
    bool blocked_ = false;
    float blockedWay_[2] = {};
    float addedAll_ = 0.0f;
    float pushedAll_ = 0.0f;
};

// A move in the world as a move in the room: metres, with OpenXR's axes. `turn` is the
// world's heading of the room's straight ahead, as in ComposeView.
inline void WorldToRoom(const double move[2], float turn, float out[3]) {
    const double c = std::cos(turn), s = std::sin(turn);
    const double forward = c * move[0] + s * move[1];
    const double left = -s * move[0] + c * move[1];
    out[0] = static_cast<float>(-left / 100.0);
    out[1] = 0.0f;
    out[2] = static_cast<float>(-forward / 100.0);
}

}  // namespace tsv::roomfollow
