#pragma once

// A place's alarm, held (pure: no game or Windows code; reinforce_selftest, challenge_selftest and
// fortress_react_selftest). Two halves:
//
//   READING it   HoldAlarm: a change counts only once it has held. PlaceAlarm: one such state per
//                place, shared by everything that acts on a place's alarm (FortressGame.h HeldAlarm:
//                the relief director, the territory's Unseen and Swift, a death's verdict).
//   WRITING it   WriteHold: an alarm the mod raised is written again every second for a bounded time
//                (the war horn's HornHold, a stronghold's SightAlarm in FortressReact.h).
//
// Why both are needed [static, build v1053.9.1110.1020; the levels are Fortress.h AlarmName's]: an
// encounter's own update (+0xA631E0) runs over its alarm (+0x2D8):
//   -1  as made, before its first update         -> 0
//    0  nobody of it in the world                -> 1 once somebody is
//    1  normal                                   -> 0 once nobody is
//    2  alarmed: kept only while a living fighter of it has an enemy it knows of (its member's
//       +0x78 & 6, set while one of the four awareness records has state 3: +0x9506E0); else -> 1
//    3  critical: never put back by it
// So 2 written while nobody there knows of the samurai is gone at the encounter's next update (bout
// 407: 1 -> 2 at 18:30:55.459, 2 -> 1 at 18:30:55.963), 2 while somebody does stays (bout 405: from
// 18:21:00 to 18:23:11), and the war horn's 3 stays without any help.

#include <cstdint>

namespace tsv::alarmhold {

inline constexpr int kAlarmed = 2;
inline constexpr int kCritical = 3;

// --- Reading: a change counts once it has held -----------------------------------------------------
//
// Bouts 405 and 407 (2026-12-18): right after a load the read went 1 -> 2 -> 1 within 0.5 s, and each
// flap added 15 heat and started the relief clock.
//
//   - between levels under Alarmed (-1, 0, 1) at once: nothing acts on them;
//   - up to Alarmed or Critical (or Alarmed to Critical) once the read has stayed up `riseMs`
//     (four reads in a row at 0.5 s); the level that counts is the lowest read while it held;
//   - down from Alarmed or Critical once it has stayed down `lowerMs`, and to -1 (no encounter
//     near read, or the code not as expected) only after `unknownMs`: an unknown read is not a calm.
struct AlarmTimes {
    uint64_t riseMs = 1500;
    uint64_t lowerMs = 5000;
    uint64_t unknownMs = 10000;
};

struct AlarmHold {
    bool seen = false;         // a first read was taken
    int held = -1;             // the alarm that counts
    int pending = -1;          // a change waiting to hold (meaningful while waitSinceMs != 0)
    uint64_t waitSinceMs = 0;  // 0: nothing waits
    int lastRead = -1;
};

struct AlarmStep {
    bool changed = false;      // `held` changed this read (from -> to)
    int from = -1, to = -1;
    bool waits = false;        // a change began to wait this read (the first read of it)
    bool dropped = false;      // a waiting change ended without holding (a flap)
    int flapLevel = -1;        // the level that did not hold (dropped)
    uint64_t flapMs = 0;       // how long it was read (dropped)
};

// One read of the alarm at `nowMs` (> 0). Changes `h`.
inline AlarmStep HoldAlarm(AlarmHold& h, int read, uint64_t nowMs, const AlarmTimes& t = AlarmTimes{}) {
    AlarmStep r;
    if (read < -1) read = -1;
    if (read > kCritical) read = kCritical;
    h.lastRead = read;
    auto commit = [&](int to) {
        r.changed = h.held != to;
        r.from = h.held;
        r.to = to;
        h.held = to;
        h.waitSinceMs = 0;
        h.pending = -1;
    };
    if (!h.seen) {
        h.seen = true;
        if (read < kAlarmed) {
            commit(read);  // the first read, under Alarmed: as it is
            return r;
        }
    }
    if (read == h.held) {
        if (h.waitSinceMs != 0) {
            r.dropped = true;
            r.flapLevel = h.pending;
            r.flapMs = nowMs - h.waitSinceMs;
            h.waitSinceMs = 0;
            h.pending = -1;
        }
        return r;
    }
    if (read < kAlarmed && h.held < kAlarmed) {
        if (h.waitSinceMs != 0) {  // a rise was waiting: it did not hold
            r.dropped = true;
            r.flapLevel = h.pending;
            r.flapMs = nowMs - h.waitSinceMs;
        }
        commit(read);
        return r;
    }
    const bool up = read > h.held;
    const bool wasUp = h.waitSinceMs != 0 && h.pending > h.held;
    if (h.waitSinceMs == 0 || up != wasUp) {
        if (h.waitSinceMs != 0) {  // it turned the other way: the earlier wait did not hold
            r.dropped = true;
            r.flapLevel = h.pending;
            r.flapMs = nowMs - h.waitSinceMs;
        }
        h.waitSinceMs = nowMs;
        h.pending = read;
        r.waits = true;
        return r;
    }
    // The same way as the wait: up counts the lowest level read while it held, down the highest.
    if (up ? read < h.pending : read > h.pending) h.pending = read;
    const uint64_t need = up ? t.riseMs : (h.pending < 0 ? t.unknownMs : t.lowerMs);
    if (nowMs - h.waitSinceMs >= need) commit(h.pending);
    return r;
}

// One place's alarm as everybody reads it. `nowMs` is a play clock (it stands still in menus and
// cutscenes), so a pause is not time held.
inline constexpr uint64_t kPlaceReadEveryMs = 400;  // the game is read at most this often per place
inline constexpr uint64_t kPlaceGapMs = 3000;       // nobody asked this long: a waiting change waits anew
inline constexpr uint64_t kPlaceStaleMs = 10000;    // nor this long: what was held is no longer known

struct PlaceAlarm {
    AlarmHold hold;
    bool known = false;      // a level counts (false: only one or two reads so far, and they were up)
    uint64_t lastMs = 0;     // the last read (0 none)
    uint32_t flaps = 0;      // changes that did not hold
    int flapLevel = -1;      // the last of them: the level read,
    uint64_t flapMs = 0;     // and how long

    // The level that counts; -1 when none does yet.
    int Held() const { return known ? hold.held : -1; }
    bool ReadDue(uint64_t nowMs) const { return !lastMs || nowMs < lastMs || nowMs - lastMs >= kPlaceReadEveryMs; }
    void Note(int read, uint64_t nowMs) {
        if (!nowMs) nowMs = 1;
        if (lastMs && (nowMs < lastMs || nowMs - lastMs >= kPlaceStaleMs)) {
            hold = AlarmHold{};
            known = false;
        } else if (lastMs && nowMs - lastMs >= kPlaceGapMs && hold.waitSinceMs) {
            hold.waitSinceMs = nowMs;  // one read before the gap and one after are not "all along"
        }
        lastMs = nowMs;
        const AlarmStep st = HoldAlarm(hold, read, nowMs);
        // Under Alarmed the first read counts at once; a first read that is up has to hold first.
        if (st.changed || hold.waitSinceMs == 0) known = true;
        if (st.dropped) {
            ++flaps;
            flapLevel = st.flapLevel;
            flapMs = st.flapMs;
        }
    }
};

// --- Writing: raised again for a bounded time ------------------------------------------------------
//
// The game's thread asks Due each image (or look); End is true once, on the first ask after the hold.
class WriteHold {
public:
    constexpr WriteHold(uint64_t everyMs, uint64_t forMs) : everyMs_(everyMs), forMs_(forMs) {}
    void Start(uint64_t now) {
        startAt_ = now ? now : 1;
        lastAt_ = startAt_;
        ended_ = false;
    }
    bool Holding(uint64_t now) const { return startAt_ && !ended_ && now - startAt_ <= forMs_; }
    // A write is due now.
    bool Due(uint64_t now) {
        if (!Holding(now) || now - lastAt_ < everyMs_) return false;
        lastAt_ = now;
        return true;
    }
    // The hold just ran out (true once; not after Stop).
    bool End(uint64_t now) {
        if (!startAt_ || ended_ || now - startAt_ <= forMs_) return false;
        ended_ = true;
        return true;
    }
    void Stop() { ended_ = true; }
    uint64_t For(uint64_t now) const { return startAt_ && now > startAt_ ? now - startAt_ : 0; }

private:
    uint64_t everyMs_, forMs_;
    uint64_t startAt_ = 0;
    uint64_t lastAt_ = 0;
    bool ended_ = false;
};

}  // namespace tsv::alarmhold
