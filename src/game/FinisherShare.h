#pragma once

// How many enemies die in one of the game's finishers (finishers.txt `share`). The owner, 2026-12-28:
// "we need to make finishers happen less often and make slicing the default so when enemies die they
// get sliced and maybe just 1/3 of the enemies ever get a finisher".
//
// Until then every killing swing became a finisher unless the cut took a part off. Now a killing swing is
// the player's own cut, which opens the body for slicing (SliceKill.h), and about one enemy in three gets
// a finisher, not on a beat the player can count.
//
// The finishers a player asks for on purpose (both hands and the trigger, a perfect counter, the air
// dash, a stab into a broken guard) always play. They are counted, so the ordinary ones make room for them.
//
// No game or Windows code: tests/finisher_share_selftest.cpp. One thread (RealHit.cpp's hits).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

namespace tsv::finishershare {

inline constexpr float kShareDefault = 1.0f / 3.0f;
inline constexpr float kDebt = -1.0f;            // finishers asked for on purpose hold the ordinary ones back
                                                 // for this many at most: the next is never far away
inline constexpr float kSoonest = 0.4f;          // how early in its turn a finisher may come (0: any time)
inline constexpr uint64_t kSameMs = 20000;       // an enemy keeps his answer this long
inline constexpr int kKept = 16;

// finishers.txt: `share <0..1>`: 0 no ordinary finisher, 1 every killing swing (as before 2026-12-28).
inline float ParseShare(const std::string& text) {
    float share = kShareDefault;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream in(line);
        std::string word, value;
        if (!(in >> word >> value) || word != "share") continue;
        char* end = nullptr;
        const float v = std::strtof(value.c_str(), &end);
        if (end != value.c_str() && *end == '\0' && std::isfinite(v)) share = std::clamp(v, 0.0f, 1.0f);
    }
    return share;
}

class Turns {
public:
    void Seed(uint64_t s) { state_ = s | 1; Draw(); }

    // A killing swing at `enemy` (0: not known) that could be a finisher: whether it is one. The same enemy
    // asked again gets the same answer.
    bool Ordinary(uint64_t enemy, uint64_t now, float share) {
        if (enemy) {
            for (const Kept& k : kept_) {
                if (k.enemy == enemy && now - k.at < kSameMs) return k.yes;
            }
        }
        bool yes = false;
        if (share >= 1.0f) {
            yes = true;
        } else if (share > 0.0f) {
            credit_ += share;
            yes = credit_ + 1e-4f >= due_;
            if (yes) {
                credit_ -= 1.0f;
                Draw();
            }
        }
        if (enemy) {
            kept_[next_] = {enemy, now, yes};
            next_ = (next_ + 1) % kKept;
        }
        return yes;
    }

    // The player's own cut took a part off, or killed where no finisher could play: one more enemy who had none.
    void Own(float share) { credit_ = std::min(credit_ + share, 1.0f); }

    // A finisher the player asked for played.
    void Asked(float share) { credit_ = std::max(credit_ + share - 1.0f, kDebt); }

    float credit() const { return credit_; }

private:
    struct Kept {
        uint64_t enemy = 0, at = 0;
        bool yes = false;
    };
    // When in its turn the next one comes: random, so that it is not every third kill.
    void Draw() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 7;
        state_ ^= state_ << 17;
        due_ = kSoonest + (1.0f - kSoonest) * static_cast<float>(state_ >> 40) / static_cast<float>(1u << 24);
    }

    uint64_t state_ = 0x9E3779B97F4A7C15ull;
    float credit_ = 0.0f;
    float due_ = 1.0f;
    Kept kept_[kKept];
    int next_ = 0;
};

}  // namespace tsv::finishershare
