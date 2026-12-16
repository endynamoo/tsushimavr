#pragma once

// The mod's one-shot pad presses, watched for overlaps (docs/FEATURE-BASE.md "PadPressArbiter",
// P6). About ten parts press the game's buttons through the pad (xr/ViGEmGamepad.h: PressA,
// PressB, PressStart, PressBack, PressAttack, HoldY, HoldLeftShoulder, ...). Two of them pressing
// in the same short window can mean something else to the game than either meant (prompt stop's
// auto A landing on a menu's A, a finisher's X while another part holds LB).
//
// An OBSERVER today: it never blocks a press. Each press is noted with who made it, the button
// and how long it is held; a press whose group (Group: buttons that mean something together) is
// still held by another part's press is a conflict, and the game side logs it with who and when
// (rate-limited). `wouldRefuse` says what an enforcing arbiter would do with the owner
// priorities below (the lower or equal priority loses), so the logs can show whether turning it
// on would ever matter. Nothing in today's code is known to make such a pair; the logs will say.
//
// Built on Arbiter.h: one lease per group, the latest presser holding it until its press ends
// plus kSettleMs (the game reads a press over a few frames after it is let go).
//
// Pure: no game or Windows code, the clock is passed in. Any thread.

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>

#include "feature/Arbiter.h"

namespace tsv::feature::padpress {

enum class Who : uint8_t {
    Unknown,       // a press that named no one
    BlockHit,      // the real blade meeting an attack: LB (BlockHit.cpp)
    Thatch,        // the thatch hop: A or B (CameraProbe.cpp)
    BladeWipe,     // the put-away after a fight: D-pad right (CameraProbe.cpp)
    Sneak,         // the crouch keeper: B (CameraProbe.cpp)
    CutsceneSkip,  // skip_candidate: START (CutsceneSkipGame.cpp)
    InGameMenu,    // the in-game VR menu's Game and Map: START, BACK (InGameMenuGame.cpp)
    GameMenu,      // progression's screens: A (GameMenuGame.cpp)
    PromptStop,    // the prompt card's confirm: A (PromptStopGame.cpp)
    MainMenu,      // the title menu: A, B, START, D-pad (MainMenuGame.cpp)
    Mushin,        // the focus: LB let go and held again (Mushin.cpp)
    RealHit,       // finishers: X, Y, RT, LB let go (RealHit.cpp)
    StoryStamp,    // the spirit start's dismount: Y (StoryStampGame.cpp)
    MapScroll,     // the map's way: START, LB to its tab, B (HeadTracking.cpp)
    FocusGrip,     // the focus grip at the ears: BACK (HeadTracking.cpp)
    Count
};

inline const char* WhoName(Who w) {
    switch (w) {
        case Who::Unknown: return "?";
        case Who::BlockHit: return "blockhit";
        case Who::Thatch: return "thatch hop";
        case Who::BladeWipe: return "blade wipe";
        case Who::Sneak: return "sneak";
        case Who::CutsceneSkip: return "cutscene skip";
        case Who::InGameMenu: return "in-game VR menu";
        case Who::GameMenu: return "progression";
        case Who::PromptStop: return "prompt stop";
        case Who::MainMenu: return "title menu";
        case Who::Mushin: return "mushin";
        case Who::RealHit: return "realhit";
        case Who::StoryStamp: return "story stamp";
        case Who::MapScroll: return "map scroll";
        case Who::FocusGrip: return "focus grip";
        default: return "?";
    }
}

// Higher wins (only for `wouldRefuse`): a sequence the player cannot redo (the spirit start's
// dismount), then the player's own picks (the VR menu), then the menus' own steps, then
// combat, then the conveniences.
inline int Priority(Who w) {
    switch (w) {
        case Who::StoryStamp: return 90;
        case Who::InGameMenu: return 80;
        case Who::MainMenu: return 70;
        case Who::GameMenu:
        case Who::CutsceneSkip:
        case Who::MapScroll: return 60;
        case Who::RealHit:
        case Who::BlockHit:
        case Who::Mushin: return 50;
        case Who::PromptStop: return 40;
        case Who::Thatch:
        case Who::Sneak:
        case Who::FocusGrip:
        case Who::BladeWipe: return 30;
        default: return 0;
    }
}

enum class Button : uint8_t { A, B, Start, Back, X, Y, LB, RT, DpadUp, DpadDown, DpadRight, Count };

inline const char* ButtonName(Button b) {
    switch (b) {
        case Button::A: return "A";
        case Button::B: return "B";
        case Button::Start: return "START";
        case Button::Back: return "BACK";
        case Button::X: return "X";
        case Button::Y: return "Y";
        case Button::LB: return "LB";
        case Button::RT: return "RT";
        case Button::DpadUp: return "D-pad up";
        case Button::DpadDown: return "D-pad down";
        case Button::DpadRight: return "D-pad right";
        default: return "?";
    }
}

// Buttons whose presses mean something together:
//   Menu   A, B, START, BACK and the D-pad's up and down: confirm, back, pause, map, the cursor;
//          a second part's press in a menu lands on whatever the first one opened
//   Guard  LB and X: X does nothing while LB is down (GameMove.h GuardStopsX)
//   Y, RT, D-pad right: each alone
enum class Group : uint8_t { Menu, Guard, Y, RT, DpadRight, Count };

inline Group GroupOf(Button b) {
    switch (b) {
        case Button::A:
        case Button::B:
        case Button::Start:
        case Button::Back:
        case Button::DpadUp:
        case Button::DpadDown: return Group::Menu;
        case Button::X:
        case Button::LB: return Group::Guard;
        case Button::Y: return Group::Y;
        case Button::RT: return Group::RT;
        default: return Group::DpadRight;
    }
}

inline constexpr uint64_t kSettleMs = 150;     // a press still counts this long after it ends
inline constexpr uint64_t kQuietMs = 5000;     // one log line per pair of parts in this time

struct Overlap {
    bool conflict = false;      // another part's press of this group was still on
    Who other = Who::Unknown;   // that part
    Button otherButton = Button::Count;
    uint64_t otherAt = 0;       // when it pressed
    uint64_t otherUntil = 0;    // when its window ends
    bool wouldRefuse = false;   // an enforcing arbiter would refuse this press
    bool log = false;           // the first of this pair in kQuietMs: say it
    uint32_t quiet = 0;         // conflicts of this pair not logged since its last line
};

class Observer {
public:
    // A press by `who` of `button`, held `holdMs` from `nowMs`. Never refuses: says whether it
    // overlaps another part's press of the same group, and takes the group over.
    Overlap Note(Who who, Button button, uint64_t nowMs, uint64_t holdMs) {
        const size_t g = static_cast<size_t>(GroupOf(button));
        std::lock_guard lock(mutex_);  // one press at a time: look, then take the group over
        Arbiter<Who>& arb = groups_[g];
        const std::optional<Arbiter<Who>::Lease> cur = arb.Current(nowMs);
        Overlap o;
        uint64_t until = nowMs + holdMs + kSettleMs;
        if (cur && cur->owner != who) {
            o.conflict = true;
            o.other = cur->owner;
            o.otherButton = last_[g].button;
            o.otherAt = last_[g].at;
            o.otherUntil = cur->untilMs;
            o.wouldRefuse = Priority(who) <= cur->priority;
            ++conflicts_;
            Pair& p = pairs_[static_cast<size_t>(who)][static_cast<size_t>(cur->owner)];
            if (!p.loggedAt || nowMs - p.loggedAt >= kQuietMs) {
                o.log = true;
                o.quiet = p.quiet;
                p.loggedAt = nowMs ? nowMs : 1;
                p.quiet = 0;
            } else {
                ++p.quiet;
            }
            arb.Release(*cur);  // an observer: the newest press holds the group
        } else if (cur && cur->untilMs > until) {
            until = cur->untilMs;  // the same part's shorter press never shortens its own window
        }
        arb.Ask(who, Priority(who), nowMs, until);
        last_[g].button = button;
        last_[g].at = nowMs;
        return o;
    }

    // Who holds a group's window now (none: free).
    std::optional<Who> Holder(Group g, uint64_t nowMs) { return groups_[static_cast<size_t>(g)].Owner(nowMs); }
    uint32_t Conflicts() const {
        std::lock_guard lock(mutex_);
        return conflicts_;
    }

private:
    struct Last {
        Button button = Button::Count;
        uint64_t at = 0;
    };
    struct Pair {
        uint64_t loggedAt = 0;
        uint32_t quiet = 0;
    };

    std::array<Arbiter<Who>, static_cast<size_t>(Group::Count)> groups_;
    mutable std::mutex mutex_;
    std::array<Last, static_cast<size_t>(Group::Count)> last_{};
    std::array<std::array<Pair, static_cast<size_t>(Who::Count)>, static_cast<size_t>(Who::Count)> pairs_{};
    uint32_t conflicts_ = 0;
};

}  // namespace tsv::feature::padpress
