#pragma once

// The gesture guard (2026-12-18, the owner: "Also clap/seal can trigger horse call and ibuki can
// trigger map we need to improve protection against accidental triggers"; docs/GESTURES.md).
//
// One arbiter the hand gestures ask before they fire. The stances that hold the hands are noted
// every input frame (the owners); the gestures that use the same hands ask whether one of them
// holds them off now. The evidence (captures/bout380, bout382):
//   - 07:59:23.966 and 08:19:39.038: the horse call fired while the jutsu clap was tipped (Urami's
//     L-90R-90): both thumbs on the rests, the tipped hands came within 10 cm of the mouth, and
//     the call's "no grip held" read the pad's grips, which the clap keeps from the game.
//   - 08:03:04.386: the map scroll was taken by the right grip closing into a fist at the right
//     ribs (Ibuki's chamber, "the pose TAKEN" 12 ms later): the fist gate keeps a free fist's grip
//     from everything, but only from the image the trigger closes too.
//
// The rules (Holds): the jutsu clap (forming, held or let go), a one-hand or fist seal, and both
// hands closed into free fists (Ibuki's or Raiken's chamber, the fist seal forming) hold off the
// horse call, the map scroll's take, the focus grip and a belt gadget's take, while they last and
// kAfterMs after (a gadget's take: kGadgetAfterMs after the clap or a seal, not after the fists,
// so a hand that opens from a punch grabs at once). The horse call's whistle (the thumb on the
// rest at the mouth, counting or called and still held) holds off the clap and the seals from
// forming. Mushin's stance (MushinStance.h, 2026-12-18: a weapon held, the hands at the ribs)
// holds off what the free fists do while it is held, and kAfterMs after (a gadget's take only
// while held); the clap, a seal and the whistle hold it off as they do the seals. Whichever
// began first keeps the hands: a stance noted before a gesture asks wins; a
// gesture that already holds the hands (the scroll held, the focus on) is never taken away.
// The war horn (ChallengeOverhaul.h, 2026-12-21: a free hand held at the lips) is both: the clap, a
// seal and the whistle hold it off (they reach the mouth too: the horse call's hand is at the
// mouth), kAfterMs after; and a horn held to the lips holds off the horse call and the clap and
// seals while it is held. Whichever began first keeps the hands, as for the others.
//
// A hand command to the followers (FollowerCommands.h, 2026-12-28: a free hand's grip out in front, no
// trigger) is both too: the stances hold it off (kAfterMs after; the whistle and the horn only while they
// last), and while its hand makes one that hand does nothing else.
//
// vr_input.txt `gesture_guard on|off` (on with no file or no word, shipped on): off, nothing is
// held off (the owners are still noted and logged), for a test.
//
// Pure logic, no game or OpenXR code: tested in tests/gesture_guard_selftest.cpp.

#include <cstdint>
#include <string>

namespace tsv::gestureguard {

// What holds the hands (noted each input frame).
enum class Owner : uint8_t { Clap, Seal, Fists, Whistle, Blade, Horn, Command, Count };
// What asks.
enum class Gesture : uint8_t { HorseCall, MapScroll, FocusGrip, Gadget, Signs, MushinStance, Horn, Command, Count };

inline constexpr int kOwners = static_cast<int>(Owner::Count);
inline constexpr int kGestures = static_cast<int>(Gesture::Count);

// Hands, as a mask.
inline constexpr uint8_t kLeft = 1, kRight = 2, kBoth = 3;
inline constexpr uint8_t HandBit(int side) { return side == 0 ? kLeft : side == 1 ? kRight : 0; }

inline constexpr uint64_t kAfterMs = 500;        // held off this long after a stance ends
inline constexpr uint64_t kGadgetAfterMs = 250;  // a belt gadget's take, after the clap or a seal
inline constexpr uint64_t kLogEveryMs = 2000;    // one hold-off line per gesture at most this often
inline constexpr uint64_t kSummaryMs = 10000;    // the 10 s line

inline const char* OwnerName(Owner o) {
    switch (o) {
        case Owner::Clap: return "the jutsu clap";
        case Owner::Seal: return "a one-hand or fist seal";
        case Owner::Fists: return "both hands closed into free fists (Ibuki's or Raiken's chamber)";
        case Owner::Whistle: return "the horse call's whistle";
        case Owner::Blade: return "Mushin's stance (a weapon held, the hands at the ribs)";
        case Owner::Horn: return "the war horn held to the lips";
        case Owner::Command: return "a hand command to the followers";
        default: return "nothing";
    }
}

inline const char* GestureName(Gesture g) {
    switch (g) {
        case Gesture::HorseCall: return "the horse call";
        case Gesture::MapScroll: return "the map scroll";
        case Gesture::FocusGrip: return "the focus grip";
        case Gesture::Gadget: return "a belt gadget's take";
        case Gesture::Signs: return "the jutsu clap and seals";
        case Gesture::MushinStance: return "Mushin's stance";
        case Gesture::Horn: return "the war horn";
        case Gesture::Command: return "a hand command to the followers";
        default: return "?";
    }
}

// Whether `o` holds `g` off, and how long after it ends (ms); -1: never.
inline int64_t Holds(Owner o, Gesture g) {
    switch (o) {
        case Owner::Clap:
        case Owner::Seal:
            switch (g) {
                case Gesture::HorseCall:
                case Gesture::MapScroll:
                case Gesture::FocusGrip: return static_cast<int64_t>(kAfterMs);
                case Gesture::Gadget: return static_cast<int64_t>(kGadgetAfterMs);
                case Gesture::MushinStance: return static_cast<int64_t>(kAfterMs);
                case Gesture::Horn: return static_cast<int64_t>(kAfterMs);
                case Gesture::Command: return static_cast<int64_t>(kAfterMs);
                default: return -1;
            }
        case Owner::Fists:
            switch (g) {
                case Gesture::HorseCall:
                case Gesture::MapScroll:
                case Gesture::FocusGrip: return static_cast<int64_t>(kAfterMs);
                case Gesture::Command: return static_cast<int64_t>(kAfterMs);
                case Gesture::Gadget: return 0;  // only while both are fists
                default: return -1;              // the fist seal is made of them
            }
        case Owner::Whistle:
            if (g == Gesture::Horn) return static_cast<int64_t>(kAfterMs);
            return g == Gesture::Signs || g == Gesture::MushinStance || g == Gesture::Command ? 0 : -1;
        case Owner::Horn:
            return g == Gesture::HorseCall || g == Gesture::Signs || g == Gesture::Command ? 0 : -1;
        case Owner::Command:
            return g == Gesture::Command ? -1 : 0;  // everything else waits while one is being made
        case Owner::Blade:
            switch (g) {
                case Gesture::HorseCall:
                case Gesture::MapScroll:
                case Gesture::FocusGrip: return static_cast<int64_t>(kAfterMs);
                case Gesture::Command: return static_cast<int64_t>(kAfterMs);
                case Gesture::Gadget: return 0;  // only while held
                default: return -1;
            }
        default:
            return -1;
    }
}

// Both hands closed into fists (grip and trigger, the player's own), each holding nothing: the
// Fists owner (Raiken.h kFist, the chamber's own threshold).
inline constexpr float kFist = 0.6f;
inline bool BothFreeFists(const float grip[2], const float trigger[2], const bool free[2]) {
    for (int side = 0; side < 2; ++side) {
        if (!(grip[side] >= kFist && trigger[side] >= kFist && free[side])) return false;
    }
    return true;
}

// The Horn owner's hands from the pose job's note (`hands`), as of this input frame: never a hand whose
// thumb is down now (`thumb` per hand: 1 down, 0 up, -1 not known). The note is an image old, so a
// thumb going down at the mouth (the horse call) met the horn still noted, and HorseCall.h drops a call
// held off once until its whole pose is left: the horse never came (the release review, 2026-12-22).
inline uint8_t HornOwns(uint8_t hands, const int thumb[2]) {
    for (int side = 0; side < 2; ++side) {
        if (thumb[side] == 1) hands &= static_cast<uint8_t>(~HandBit(side));
    }
    return hands & kBoth;
}

struct Settings {
    bool on = true;
    bool operator==(const Settings& o) const { return on == o.on; }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// vr_input.txt's `gesture_guard on|off` (also 1/0, true/false; case does not matter). Anything else
// leaves it on. The file's other words are DirectAsk.h's, Intents.h's and PadInject.h's.
inline Settings Parse(const std::string& text) {
    Settings s;
    std::string prev, word;
    auto flush = [&] {
        if (word.empty()) return;
        if (prev == "gesture_guard") {
            if (word == "off" || word == "0" || word == "false") s.on = false;
            if (word == "on" || word == "1" || word == "true") s.on = true;
        }
        prev = word;
        word.clear();
    };
    for (char ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_') {
            word += ch;
        } else {
            flush();
        }
    }
    flush();
    return s;
}

class Guard {
public:
    void Set(const Settings& s) { settings_ = s; }
    const Settings& settings() const { return settings_; }

    // Every input frame, for each owner: the hands it holds now (kLeft | kRight; 0 none).
    void Note(Owner o, uint8_t hands, uint64_t now) {
        if (o >= Owner::Count) return;
        Slot& s = slots_[static_cast<int>(o)];
        hands &= kBoth;
        if (hands != 0) {
            if (s.hands == 0) s.since = now;
            s.hands = hands;
            s.last = hands;
            s.ended = false;
        } else if (s.hands != 0) {
            s.hands = 0;
            s.ended = true;
            s.endedAt = now;
        }
    }

    // The hands `o` holds now (0 none).
    uint8_t Hands(Owner o) const { return o < Owner::Count ? slots_[static_cast<int>(o)].hands : 0; }

    // The owner that holds `g` off for the hand `side` (0 left, 1 right; -1 either) now, or
    // Owner::Count when none does (or the guard is off). Of several, the one that began first.
    Owner HeldOff(Gesture g, int side, uint64_t now) const {
        if (!settings_.on) return Owner::Count;
        const uint8_t mask = side < 0 ? kBoth : HandBit(side);
        Owner best = Owner::Count;
        uint64_t bestSince = 0;
        for (int i = 0; i < kOwners; ++i) {
            const Owner o = static_cast<Owner>(i);
            const int64_t after = Holds(o, g);
            if (after < 0) continue;
            const Slot& s = slots_[i];
            bool holds = (s.hands & mask) != 0;
            if (!holds && s.ended && (s.last & mask) != 0 && now >= s.endedAt &&
                now - s.endedAt < static_cast<uint64_t>(after)) {
                holds = true;
            }
            if (holds && (best == Owner::Count || s.since < bestSince)) {
                best = o;
                bestSince = s.since;
            }
        }
        return best;
    }

    // A hold-off happened now: counted for the 10 s line; true when it should be logged (the
    // first of `g` in kLogEveryMs, or another owner than the last line's).
    bool Report(Gesture g, Owner o, uint64_t now) {
        if (g >= Gesture::Count) return false;
        const int k = static_cast<int>(g);
        ++count_[k];
        if (logged_[k] && lastOwner_[k] == o && now >= loggedAt_[k] && now - loggedAt_[k] < kLogEveryMs) {
            return false;
        }
        logged_[k] = true;
        loggedAt_[k] = now;
        lastOwner_[k] = o;
        return true;
    }

    // Every kSummaryMs: true with the hold-offs counted since the last (then cleared). The caller
    // logs it when any is not zero, or when an owner held the hands in that time.
    bool Summary(uint64_t now, int counts[kGestures]) {
        if (summaryAt_ == 0) summaryAt_ = now == 0 ? 1 : now;
        if (now < summaryAt_ || now - summaryAt_ < kSummaryMs) return false;
        summaryAt_ = now;
        for (int k = 0; k < kGestures; ++k) {
            counts[k] = count_[k];
            count_[k] = 0;
        }
        return true;
    }

private:
    struct Slot {
        uint8_t hands = 0;  // now
        uint8_t last = 0;   // the last hands it held (for the time after)
        uint64_t since = 0;
        bool ended = false;
        uint64_t endedAt = 0;
    };
    Settings settings_;
    Slot slots_[kOwners];
    int count_[kGestures] = {};
    bool logged_[kGestures] = {};
    uint64_t loggedAt_[kGestures] = {};
    Owner lastOwner_[kGestures] = {};
    uint64_t summaryAt_ = 0;
};

}  // namespace tsv::gestureguard
