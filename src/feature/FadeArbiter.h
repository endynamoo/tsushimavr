#pragma once

// The mod's fade to black has one owner at a time (docs/FEATURE-BASE.md "FadeArbiter", P6).
// fade::ToBlack / fade::FromBlack (xr/Fade.h) ask here first; xr/Fade.cpp applies a granted
// ask to the fader and logs a refused one once.
//
//   ToBlack(who)    granted when the fade is free, lapsed, already `who`'s (a renewal), or held
//                   by a lower priority (taken over: `took` names the owner pushed out, whose
//                   reason the game side drops; the black itself never lifts in between).
//                   Refused while an owner of the same or a higher priority holds it.
//   FromBlack(who)  granted when the fade is `who`'s (and frees it) or free (nothing to lift
//                   but `who`'s own reason, as before). Refused while another owner holds it:
//                   a FromBlack can never lift another owner's black.
//
// A hold lapses kLeaseMs after the last ToBlack, as the fader's own cap (fade::kMostHoldMs)
// lets the black go: a stuck owner never keeps the fade from the others for longer.
// `firstOfKind` is set on the first decision of each (owner, ask, verdict) since the holder
// last changed, so the log has one line per kind and never one per frame.
//
// Today one part fades: the story stamp's spirit start. Nothing of its sequence is refused.
// Pure: no game or Windows code, the clock is passed in. Any thread.

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>

#include "feature/Arbiter.h"

namespace tsv::feature::fadearb {

enum class Owner : uint8_t {
    SpiritStart,  // the story stamp's spirit start (StoryStampGame.cpp)
    Mod,          // any other call (fade::ToBlack's default)
    Count
};

inline const char* OwnerName(Owner o) {
    switch (o) {
        case Owner::SpiritStart: return "the spirit start";
        case Owner::Mod: return "the mod";
        default: return "?";
    }
}

inline int Priority(Owner o) {
    switch (o) {
        case Owner::SpiritStart: return 100;
        case Owner::Mod: return 10;
        default: return 0;
    }
}

inline constexpr uint64_t kLeaseMs = 120000;  // == fade::kMostHoldMs (xr/Fade.cpp checks)

enum class Ask : uint8_t { ToBlack, FromBlack, Count };

struct Decision {
    bool granted = false;
    std::optional<Owner> holder;  // who held the fade when asked (none: free)
    std::optional<Owner> took;    // ToBlack only: the lower owner this ask pushed out
    bool released = false;        // FromBlack only: the ask freed the fade
    bool firstOfKind = false;
};

class FadeArbiter {
public:
    Decision ToBlack(Owner who, uint64_t nowMs) {
        const std::optional<Arbiter<Owner>::Lease> before = arbiter_.Current(nowMs);
        const Arbiter<Owner>::Lease lease = arbiter_.Ask(who, Priority(who), nowMs, nowMs + kLeaseMs);
        Decision d;
        if (before) d.holder = before->owner;
        d.granted = lease.granted();
        if (d.granted && before && before->owner != who) d.took = before->owner;
        Note(who, Ask::ToBlack, d, nowMs);
        return d;
    }

    Decision FromBlack(Owner who, uint64_t nowMs) {
        const std::optional<Arbiter<Owner>::Lease> before = arbiter_.Current(nowMs);
        Decision d;
        if (before) d.holder = before->owner;
        if (!before) {
            d.granted = true;
        } else if (before->owner == who) {
            d.granted = true;
            d.released = arbiter_.Release(*before);
        }
        Note(who, Ask::FromBlack, d, nowMs);
        return d;
    }

    std::optional<Owner> Holder(uint64_t nowMs) { return arbiter_.Owner(nowMs); }
    uint32_t Refused() const {
        std::lock_guard lock(mutex_);
        return refused_;
    }

private:
    void Note(Owner who, Ask ask, Decision& d, uint64_t nowMs) {
        const std::optional<Arbiter<Owner>::Lease> now = arbiter_.Current(nowMs);
        std::lock_guard lock(mutex_);
        const uint32_t serial = now ? now->serial : 0;
        if (serial != seenSerial_) {  // a new holder (or none): every kind may be said again
            seenSerial_ = serial;
            seen_.fill(false);
        }
        if (!d.granted) ++refused_;
        const size_t kind = (static_cast<size_t>(who) * static_cast<size_t>(Ask::Count) + static_cast<size_t>(ask)) * 2 +
                            (d.granted ? 1 : 0);
        d.firstOfKind = !seen_[kind];
        seen_[kind] = true;
    }

    static constexpr size_t kKinds = static_cast<size_t>(Owner::Count) * static_cast<size_t>(Ask::Count) * 2;

    Arbiter<Owner> arbiter_;
    mutable std::mutex mutex_;
    std::array<bool, kKinds> seen_{};
    uint32_t seenSerial_ = 0;
    uint32_t refused_ = 0;
};

}  // namespace tsv::feature::fadearb
