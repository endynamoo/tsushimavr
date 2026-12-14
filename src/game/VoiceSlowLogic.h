#pragma once
// The enemy voices in the slow motion (voice_slow.txt, docs/VOICE-SLOWDOWN-RESEARCH.md): the
// pure part. While Mushin's slow time or the game's own parry slow motion runs, the voices the
// game's slow-motion audio state did NOT lower (the enemies' shouts, by the owner's ear,
// 2026-12-14: "everything sounds slowed down except the enemies") get the same pitch drop the
// state gives the others, added at Wwise's pitch node (GameSound.cpp), and nothing after.
// Header only, no Windows: tested in tests/game_sound_selftest.cpp.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/VoicePitchLogic.h"

namespace tsv::gamesound::voiceslow {

// --- voice_slow.txt ---------------------------------------------------------------------------
//
// Shipped empty: the drop is measured live (the median of the voices the game lowered), -1200
// cents (half speed) when nothing was measured yet. Words, one a line, # starts a comment:
//   cents <n>     the drop in cents instead of the measured one (-1200 = half speed,
//                 -3986 = a tenth); within [-9600, 0]
//   settle <ms>   how long after the slow motion begins the voices are sorted (the game's state
//                 needs a moment to lower its sounds); 50 to 2000, default 250
//   ramp <ms>     the drop eases in over this, and back out at the end; 0 to 2000, default 150
//   keep_player   the player's own game object is slowed too (it is skipped by default)

inline constexpr float kFallbackCents = -1200.0f;  // half speed: slow and deep, still a voice
inline constexpr float kMinCents = -9600.0f;
inline constexpr uint64_t kDefaultSettleMs = 250;
inline constexpr uint64_t kDefaultRampMs = 150;
// The tick stops (a load, a hang): the audio thread adds nothing once the game thread's last
// word is older than this.
inline constexpr uint64_t kStaleMs = 1000;

struct Settings {
    bool hasCents = false;
    float cents = kFallbackCents;
    uint64_t settleMs = kDefaultSettleMs;
    uint64_t rampMs = kDefaultRampMs;
    bool keepPlayer = false;
    int errors = 0;  // lines not understood
};

namespace detail {

inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
        size_t j = i;
        while (j < line.size() && line[j] != ' ' && line[j] != '\t' && line[j] != '\r') ++j;
        if (j > i) out.push_back(line.substr(i, j - i));
        i = j;
    }
    return out;
}

inline bool Number(const std::string& s, double* out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (!end || *end != 0 || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

}  // namespace detail

inline Settings ParseSettings(const std::string& text) {
    Settings s;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const auto w = detail::Words(line);
        if (w.empty()) continue;
        double v = 0.0;
        if (w[0] == "cents" && w.size() == 2 && detail::Number(w[1], &v) && v <= 0.0 &&
            v >= kMinCents) {
            s.hasCents = true;
            s.cents = static_cast<float>(v);
        } else if (w[0] == "settle" && w.size() == 2 && detail::Number(w[1], &v) && v >= 50.0 &&
                   v <= 2000.0) {
            s.settleMs = static_cast<uint64_t>(v);
        } else if (w[0] == "ramp" && w.size() == 2 && detail::Number(w[1], &v) && v >= 0.0 &&
                   v <= 2000.0) {
            s.rampMs = static_cast<uint64_t>(v);
        } else if (w[0] == "keep_player" && w.size() == 1) {
            s.keepPlayer = true;
        } else {
            ++s.errors;
        }
    }
    return s;
}

// --- Which voices get the drop ----------------------------------------------------------------
//
// A voice's mark in the table (VoiceTable::SetMark): the episode's number times 4 plus its kind,
// so a new episode makes every old mark stale without touching the table.

enum class Kind : uint32_t { Undecided = 0, Lowered = 1, Chosen = 2, Skipped = 3 };

inline uint32_t MarkOf(uint32_t episode, Kind kind) {
    return (episode << 2) | static_cast<uint32_t>(kind);
}
inline uint32_t EpisodeOf(uint32_t mark) { return mark >> 2; }
inline Kind KindOf(uint32_t mark) { return static_cast<Kind>(mark & 3u); }

// A voice that started during the slow motion has no "before": it counts as lowered by the game
// when its pitch is already below half the state's drop (and below kLoweredCents).
inline float NewVoiceLoweredBelow(float stateDrop) {
    return std::min(kLoweredCents, 0.5f * std::min(stateDrop, 0.0f));
}

// The voice choice (the probe's rule 1, with rule 2 as a guard):
//   - its game object is the global 2D one (4: UI, music, mixes) or the player's -> Skipped;
//   - once lowered by the game in this episode, it stays Lowered (the state's ramp may pass
//     through "not yet lowered" on its way down; never two drops on one voice);
//   - else it is Lowered when its pitch fell by kLoweredCents or more since before the slow
//     motion, or (no before) when it is already below NewVoiceLoweredBelow;
//   - else Chosen: the game's state did not reach it, the mod slows it.
inline Kind Classify(bool hasBefore, float beforeCents, float nowCents, float stateDrop,
                     bool excluded, Kind previous) {
    if (excluded) return Kind::Skipped;
    if (previous == Kind::Lowered) return Kind::Lowered;
    const bool lowered = hasBefore ? nowCents - beforeCents <= kLoweredCents
                                   : nowCents <= NewVoiceLoweredBelow(stateDrop);
    return lowered ? Kind::Lowered : Kind::Chosen;
}

// The game object of a voice is skipped when it is the global one, AK's invalid one, or the
// player's (0: not known).
inline bool ExcludedObject(uint64_t object, uint64_t player, bool keepPlayer) {
    if (object == 4 || object == ~0ull) return true;
    return !keepPlayer && player != 0 && object == player;
}

// Where the drop came from, for the log.
enum class Source { File, Measured, Last, Fallback };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::File: return "voice_slow.txt's cents";
        case Source::Measured: return "measured now";
        case Source::Last: return "measured in an earlier slow motion";
        default: return "the fallback, nothing measured yet";
    }
}

// The drop in cents to add to the chosen voices: the file's, else the median of the lowered
// voices' changes now, else the last one measured, else -1200. Within [kMinCents, 0].
inline float TargetCents(const Settings& s, int measuredCount, float measuredMedian,
                         bool hasLast, float last, Source* source) {
    float c = kFallbackCents;
    Source src = Source::Fallback;
    if (s.hasCents) {
        c = s.cents;
        src = Source::File;
    } else if (measuredCount > 0 && std::isfinite(measuredMedian)) {
        c = measuredMedian;
        src = Source::Measured;
    } else if (hasLast && std::isfinite(last)) {
        c = last;
        src = Source::Last;
    }
    if (source) *source = src;
    return std::clamp(c, kMinCents, 0.0f);
}

// --- The slow motion's timeline (the game thread) ---------------------------------------------
//
// slow: Mushin's slow time, the focus's state pushed, or the game's time scale below 0.5. The
// voices are sorted from `settle` ms after it begins; the drop eases in over `ramp` from then,
// and out over `ramp` after it ends. The episode closes when the drop is back at 0: the voices
// are the game's own again, exactly.

enum class Event { None, Started, Sorting, Ending, Ended };

class Timeline {
public:
    Event Update(bool slow, uint64_t now, uint64_t settleMs, uint64_t rampMs) {
        const uint64_t dt = last_ ? now - last_ : 0;
        last_ = now;
        Event ev = Event::None;
        if (!active_) {
            if (!slow) return Event::None;
            active_ = true;
            slow_ = true;
            sorting_ = false;
            level_ = 0.0f;
            ++episode_;
            startMs_ = now;
            return Event::Started;
        }
        if (slow && !slow_) {
            slow_ = true;  // back in the slow motion while easing out: the same episode
        } else if (!slow && slow_) {
            slow_ = false;
            endMs_ = now;
            ev = Event::Ending;
        }
        if (slow_ && !sorting_ && now >= startMs_ + settleMs) {
            sorting_ = true;
            level_ = rampMs ? 0.0f : 1.0f;
            return Event::Sorting;  // the drop eases in from here
        }
        const float goal = slow_ && sorting_ ? 1.0f : 0.0f;
        const float step = rampMs ? static_cast<float>(dt) / static_cast<float>(rampMs) : 1.0f;
        level_ = goal > level_ ? std::min(goal, level_ + step) : std::max(goal, level_ - step);
        if (!slow_ && level_ <= 0.0f) {
            active_ = false;
            sorting_ = false;
            level_ = 0.0f;
            return Event::Ended;
        }
        return ev;
    }

    bool active() const { return active_; }
    bool slow() const { return slow_; }
    bool sorting() const { return active_ && sorting_; }
    float level() const { return active_ ? level_ : 0.0f; }
    uint32_t episode() const { return episode_; }
    uint64_t startMs() const { return startMs_; }
    uint64_t endMs() const { return endMs_; }

private:
    bool active_ = false;
    bool slow_ = false;
    bool sorting_ = false;
    float level_ = 0.0f;
    uint32_t episode_ = 0;
    uint64_t startMs_ = 0, endMs_ = 0, last_ = 0;
};

// --- The player's game object ------------------------------------------------------------------
//
// Not known from the game's code: learned as the busiest object of the last seconds' events
// (the player's footsteps, cloth, sword: docs/GAME-SOUND.md, "Jin's object is the one most other
// events of his use"), when it clearly leads (at least 8 events and 1.5 times the next). Else
// the previous answer stays.
inline uint64_t BusiestObject(const std::vector<std::pair<uint64_t, int>>& counts,
                              uint64_t previous) {
    uint64_t best = 0;
    int most = 0, next = 0;
    for (const auto& [object, n] : counts) {
        if (object < 16 || object == ~0ull) continue;
        if (n > most) {
            next = most;
            most = n;
            best = object;
        } else if (n > next) {
            next = n;
        }
    }
    if (most >= 8 && most * 2 >= next * 3) return best;
    return previous;
}

}  // namespace tsv::gamesound::voiceslow
