#pragma once

// One owner per shared thing (docs/FEATURE-BASE.md "Arbiter"). The generalisation of
// clockslot (CutsceneSkipGame.h): an owner asks with a priority and an expiry, gets a lease,
// renews it by asking again, and releases it. A lease that is not renewed lapses at its
// expiry, so a stuck owner cannot hold the thing for ever.
//
//   Ask(owner, priority, nowMs, untilMs)  granted when the thing is free, lapsed, already this
//                                         owner's (a renewal), or held at a lower priority
//   Release(lease) / Release(owner)       only the current holder's lease frees it
//   Owner(nowMs)                          who holds it now (none once lapsed)
//   Allows(owner, nowMs)                  free, or held by this owner
//
// Pure: no game or Windows code, the clock is passed in. Any thread (one mutex).

#include <cstdint>
#include <mutex>
#include <optional>

namespace tsv::feature {

template <typename OwnerT>
class Arbiter {
public:
    struct Lease {
        OwnerT owner{};
        int priority = 0;
        uint64_t untilMs = 0;
        uint32_t serial = 0;  // 0: not granted
        bool granted() const { return serial != 0; }
        explicit operator bool() const { return granted(); }
    };

    // `untilMs` is when the lease lapses unless asked again (renewed) before then.
    Lease Ask(OwnerT who, int priority, uint64_t nowMs, uint64_t untilMs) {
        std::lock_guard lock(mutex_);
        LapseLocked(nowMs);
        if (held_ && !(held_->owner == who) && priority <= held_->priority) return Lease{};
        if (held_ && !(held_->owner == who)) ++preempted_;
        const bool renewal = held_ && held_->owner == who;
        Lease l;
        l.owner = who;
        l.priority = priority;
        l.untilMs = untilMs;
        l.serial = renewal ? held_->serial : NextSerial();
        held_ = l;
        return l;
    }

    // Frees the thing if `lease` is still the one that holds it (a lease taken over by another
    // owner, or lapsed and granted again, does nothing). True if it freed it.
    bool Release(const Lease& lease) {
        std::lock_guard lock(mutex_);
        if (!lease.granted() || !held_ || held_->serial != lease.serial) return false;
        held_.reset();
        return true;
    }
    // Frees the thing if `who` holds it.
    bool Release(OwnerT who) {
        std::lock_guard lock(mutex_);
        if (!held_ || !(held_->owner == who)) return false;
        held_.reset();
        return true;
    }

    std::optional<OwnerT> Owner(uint64_t nowMs) {
        std::lock_guard lock(mutex_);
        LapseLocked(nowMs);
        if (!held_) return std::nullopt;
        return held_->owner;
    }
    std::optional<Lease> Current(uint64_t nowMs) {
        std::lock_guard lock(mutex_);
        LapseLocked(nowMs);
        return held_;
    }

    bool Allows(OwnerT who, uint64_t nowMs) {
        std::lock_guard lock(mutex_);
        LapseLocked(nowMs);
        return !held_ || held_->owner == who;
    }

    // Leases that lapsed unreleased, and holders pushed out by a higher priority (Health).
    uint32_t Lapsed() const {
        std::lock_guard lock(mutex_);
        return lapsed_;
    }
    uint32_t Preempted() const {
        std::lock_guard lock(mutex_);
        return preempted_;
    }

private:
    void LapseLocked(uint64_t nowMs) {
        if (held_ && nowMs >= held_->untilMs) {
            held_.reset();
            ++lapsed_;
        }
    }
    uint32_t NextSerial() {
        if (++serial_ == 0) ++serial_;
        return serial_;
    }

    mutable std::mutex mutex_;
    std::optional<Lease> held_;
    uint32_t serial_ = 0;
    uint32_t lapsed_ = 0;
    uint32_t preempted_ = 0;
};

}  // namespace tsv::feature
