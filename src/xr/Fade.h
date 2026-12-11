#pragma once

#include <cstdint>
#include <cstring>
#include <optional>

#include "feature/FadeArbiter.h"

namespace tsv::feature {
class Feature;
}

// The mod's fade to black, as a call (docs/STORY-STAMP.md "Spirit start"). The headset draws it
// with the vignette pass's fade (the whole view toward black, as the fade into Jin's eyes and
// Kage-Kubi's black-out) and, once fully black, the seamless boot's black quad fixed to the head
// (xr/HeadTracking.cpp), so the view is black even before the vignette's pipeline is made.
//
// Held while a reason is active: ToBlack(seconds, reason) adds the reason and fades in over
// `seconds`; FromBlack(seconds, reason) takes it away, and when no reason is left the view comes
// back over `seconds`. A reason held longer than kMostHoldMs is let go (a stuck sequence must
// never leave the player in the dark). The pure part (Fader) is tested by fade_selftest.
namespace tsv::fade {

inline constexpr int kMostReasons = 8;
inline constexpr uint64_t kMostHoldMs = 120000;  // the black is let go after this, whatever holds it
inline constexpr float kMostSeconds = 10.0f;     // a ramp's length is clamped to this

class Fader {
public:
    // Adds `reason` (a name, copied) and ramps toward black over `seconds` from where the level
    // is now. Returns whether the reason was new.
    bool ToBlack(const char* reason, float seconds, uint64_t now) {
        const bool added = Add(reason);
        if (!heldSince_) heldSince_ = now ? now : 1;
        if (to_ < 1.0f) Ramp(1.0f, seconds, now);
        return added;
    }

    // Takes `reason` away; with none left, ramps back to clear over `seconds`. Returns whether
    // the reason was held.
    bool FromBlack(const char* reason, float seconds, uint64_t now) {
        const bool had = Remove(reason);
        if (count_ == 0) {
            heldSince_ = 0;
            if (to_ > 0.0f) Ramp(0.0f, seconds, now);
        }
        return had;
    }

    // Lets every reason go (the safety cap): ramps back over `seconds`. Returns how many held.
    int ReleaseAll(float seconds, uint64_t now) {
        const int n = count_;
        count_ = 0;
        heldSince_ = 0;
        if (to_ > 0.0f) Ramp(0.0f, seconds, now);
        return n;
    }

    // Held longer than `mostMs` (0: never).
    bool Stuck(uint64_t now, uint64_t mostMs) const {
        return count_ > 0 && heldSince_ && mostMs && now > heldSince_ && now - heldSince_ > mostMs;
    }

    // 0 clear .. 1 black.
    float Level(uint64_t now) const {
        if (durationMs_ == 0 || now >= start_ + durationMs_) return to_;
        if (now <= start_) return from_;
        const float t = static_cast<float>(now - start_) / static_cast<float>(durationMs_);
        return from_ + (to_ - from_) * t;
    }

    bool Held() const { return count_ > 0; }
    bool FullBlack(uint64_t now) const { return Level(now) >= 0.999f; }
    int Reasons() const { return count_; }
    const char* Reason(int i) const { return i >= 0 && i < count_ ? names_[i] : ""; }

private:
    static constexpr size_t kNameSize = 32;

    void Ramp(float to, float seconds, uint64_t now) {
        from_ = Level(now);
        to_ = to;
        start_ = now;
        if (!(seconds > 0.0f)) seconds = 0.0f;  // also NaN
        if (seconds > kMostSeconds) seconds = kMostSeconds;
        durationMs_ = static_cast<uint64_t>(seconds * 1000.0f + 0.5f);
    }

    int Find(const char* reason) const {
        for (int i = 0; i < count_; ++i) {
            if (std::strncmp(names_[i], reason, kNameSize - 1) == 0) return i;
        }
        return -1;
    }

    bool Add(const char* reason) {
        if (!reason) reason = "?";
        if (Find(reason) >= 0) return false;
        if (count_ >= kMostReasons) return false;  // held anyway (there are reasons)
        size_t n = 0;
        for (; n + 1 < kNameSize && reason[n]; ++n) names_[count_][n] = reason[n];
        names_[count_][n] = '\0';
        ++count_;
        return true;
    }

    bool Remove(const char* reason) {
        if (!reason) reason = "?";
        const int i = Find(reason);
        if (i < 0) return false;
        for (int j = i; j + 1 < count_; ++j) std::memcpy(names_[j], names_[j + 1], kNameSize);
        --count_;
        return true;
    }

    char names_[kMostReasons][kNameSize] = {};
    int count_ = 0;
    float from_ = 0.0f, to_ = 0.0f;
    uint64_t start_ = 0, durationMs_ = 0, heldSince_ = 0;
};

// The fader with one owner at a time (feature/FadeArbiter.h): every ask goes to the arbiter
// first, and only a granted one reaches the fader. When a higher owner takes the black over,
// the owner pushed out has its reason dropped (the new reason is already held, so the level
// does not move). Pure, as Fader; xr/Fade.cpp holds one under its mutex.
class OwnedFader {
public:
    using Owner = feature::fadearb::Owner;
    // `dropped`, if given, is set to whether a pushed-out owner's reason was dropped.
    feature::fadearb::Decision ToBlack(Owner who, const char* reason, float seconds, uint64_t now,
                                       bool* dropped = nullptr) {
        if (dropped) *dropped = false;
        const feature::fadearb::Decision d = arbiter_.ToBlack(who, now);
        if (!d.granted) return d;
        if (!reason) reason = "?";
        fader_.ToBlack(reason, seconds, now);
        char* mine = reasons_[static_cast<size_t>(who)];
        size_t n = 0;
        for (; n + 1 < kNameSize && reason[n]; ++n) mine[n] = reason[n];
        mine[n] = '\0';
        if (d.took) {
            char* old = reasons_[static_cast<size_t>(*d.took)];
            const bool had = old[0] && std::strcmp(old, mine) != 0 && fader_.FromBlack(old, seconds, now);
            if (dropped) *dropped = had;
            old[0] = '\0';
        }
        return d;
    }
    feature::fadearb::Decision FromBlack(Owner who, const char* reason, float seconds, uint64_t now) {
        const feature::fadearb::Decision d = arbiter_.FromBlack(who, now);
        if (!d.granted) return d;
        fader_.FromBlack(reason, seconds, now);
        reasons_[static_cast<size_t>(who)][0] = '\0';
        return d;
    }

    Fader& fader() { return fader_; }
    const Fader& fader() const { return fader_; }
    std::optional<Owner> Holder(uint64_t now) { return arbiter_.Holder(now); }

private:
    static constexpr size_t kNameSize = 32;
    Fader fader_;
    feature::fadearb::FadeArbiter arbiter_;
    char reasons_[static_cast<size_t>(Owner::Count)][kNameSize] = {};
};

// --- The game's calls (xr/Fade.cpp): any thread -----------------------------------------------

// Who asks (feature/FadeArbiter.h): one owner holds the fade at a time. An ask the arbiter
// refuses changes nothing and is logged once (a lower priority's ToBlack while another holds
// the black, or any FromBlack of an owner that does not hold it).
using Owner = feature::fadearb::Owner;

// Toward black over `seconds`, held while `reason` is (a short name, also for the log).
void ToBlack(float seconds, const char* reason = "mod", Owner who = Owner::Mod);
// `reason` let go; with none left the view comes back over `seconds`.
void FromBlack(float seconds, const char* reason = "mod", Owner who = Owner::Mod);
// The vignette's pipeline will be needed soon (made ahead, so the first fade is smooth).
void Prepare();

// The headset's side (XR thread): the level now (0..1), whether the black quad should cover the
// view (fully black), and whether the vignette's pipeline is wanted for it.
float Now();
bool FullBlack();
bool Wanted();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P6): FullBlack, each
// XR frame, for the black quad (XR thread).
feature::Feature& TableRow();

}  // namespace tsv::fade
