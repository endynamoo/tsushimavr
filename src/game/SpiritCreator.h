#pragma once

// "Create your samurai" at the spirit start (docs/SPIRIT-CREATOR.md; the owner, 2026-12-18:
// "Research how we can do a "Create your samurai" moment in the spirit start so users make their
// user first"). Once the spirit start is done in a new game (its summary line:
// storystamp::SpiritStartDone() goes true there and nowhere else), the in-game VR menu opens on
// the Samurai page (the samurai creator: its out-of-body preview, its near stop of the game's
// time, the look kept per save slot), with a line and a Rise row added while the moment is open.
// Rise, or the menu closed any other way, ends it. The spirit's wake smoke on the shore waits for
// that end (`wake hold`), so the onryō rises once the samurai is made.
//
// spirit_creator.txt (not shipped: no file is off): `on` (an empty file is on too), `off`,
// `delay <ms>` (0..30000; 2000), `wake hold|free`, `test` (the moment once per mod start at the
// first play image, on any save, without the spirit start).
// Stage B (game/DeadSamurai.h; both left out unless the file says so): `body on|off|<pose>` the dead
// samurai lying near, drawn by the mod from the install: `jin` (the default, stage C) Jin's own model
// in the look he has at the moment, posed dead and textured; or one of the game's lying samurai bodies
// (kPoses), `weapons on|off` the katana and the tanto laid on the ground beside
// it (Dropped: picked up or pulled as any dropped blade), `distance <cm>` (150..600; 260) how far
// from the samurai it lies.
//
// The pure part, tested by spirit_creator_selftest: the words, the moment's stages, the wake's
// hold, the page's line and Rise row. No game, Windows or OpenXR code: the game side is
// SpiritCreatorGame.cpp.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

#include "game/InGameMenu.h"

namespace tsv::spiritcreator {

inline constexpr uint64_t kDefaultDelayMs = 2000;  // after the spirit start's summary
inline constexpr uint64_t kMostDelayMs = 30000;
inline constexpr uint64_t kPlayFreshMs = 1000;     // a play image this recent: the play view is up
inline constexpr uint64_t kAskMs = 6000;           // the page not shown this long after an ask: again
                                                   // (the menu drops an ask after kPageAskMs, 5 s)
inline constexpr int kMostAsks = 3;
inline constexpr uint64_t kMostWaitMs = 60000;     // no play view this long past the delay: given up

// The Samurai page's additions while the moment is open (one word a button: InGameMenu.h OneWord).
inline constexpr const char* kRiseRow = "spirit:rise";
inline constexpr const char* kRiseLabel = "Rise";
inline constexpr const char* kLine = "Create your samurai, then Rise.";

// --- spirit_creator.txt -------------------------------------------------------------------------

struct Config {
    bool on = false;
    uint64_t delayMs = kDefaultDelayMs;
    bool holdWake = true;  // the spirit's wake smoke waits for the moment's end
    bool test = false;     // once per mod start at the first play image, without the spirit start
    bool body = false;     // stage B: the dead samurai lying near (DeadSamurai.h)
    int pose = 0;          // its pose (DeadSamurai.h kPoses)
    bool weapons = false;  // stage B: the katana and the tanto laid beside it
    int distanceCm = 260;  // from the samurai to the body's middle
    bool ragdoll = true;   // stage C: Jin's model settled by a ragdoll on the ground (FallenRagdoll.h); off: laid out
    int bad = 0;           // words not known, or values out of range (the defaults kept)
};

// The dead samurai's bodies, by word: `jin` (the default) Jin's own model, posed lying dead and textured,
// in his default body and the prologue's broken samurai armour (the owner, 2026-12-18: "it would make more
// sense if it was jins default body with the damage samurai armor"); `own` the same model wearing what the
// samurai wears now (stage C: game/HeroBody.h; mesh null), else the game's own lying samurai bodies (gapack_meshes.psarc,
// game/ItemModelIndex.h; stage B, flat colours).
struct PoseName {
    const char* word;
    const char* mesh;  // game/ItemModelIndex.h; null: Jin's own model
};
inline constexpr PoseName kPoses[] = {
    {"jin", nullptr},
    {"down", "corpse_samurai_a_face_down_a_geom"},
    {"up", "corpse_samurai_b_face_up_a_geom"},
    {"down2", "corpse_samurai_b_face_down_a_geom"},
    {"up2", "corpse_samurai_a_face_up_a_geom"},
    {"own", nullptr},
};
inline constexpr int kPoseCount = static_cast<int>(sizeof(kPoses) / sizeof(kPoses[0]));
inline constexpr int kLeastDistanceCm = 150, kMostDistanceCm = 600;

inline bool SameConfig(const Config& a, const Config& b) {
    return a.on == b.on && a.delayMs == b.delayMs && a.holdWake == b.holdWake && a.test == b.test &&
           a.body == b.body && a.pose == b.pose && a.weapons == b.weapons && a.distanceCm == b.distanceCm &&
           a.ragdoll == b.ragdoll;
}

// The file's text; `present`: the file is there. No file: off. '#' starts a comment.
inline Config Parse(const std::string& text, bool present) {
    Config c;
    if (!present) return c;
    c.on = true;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream in(line);
        std::string w;
        while (in >> w) {
            if (w == "on") {
                c.on = true;
            } else if (w == "off") {
                c.on = false;
            } else if (w == "test") {
                c.test = true;
            } else if (w == "delay") {
                std::string v;
                char* end = nullptr;
                const long long ms = (in >> v) ? std::strtoll(v.c_str(), &end, 10) : -1;
                if (end && *end == '\0' && !v.empty() && ms >= 0 && ms <= static_cast<long long>(kMostDelayMs)) {
                    c.delayMs = static_cast<uint64_t>(ms);
                } else {
                    ++c.bad;
                }
            } else if (w == "body") {
                std::string v;
                in >> v;
                int pose = -1;
                for (int k = 0; k < kPoseCount; ++k) {
                    if (v == kPoses[k].word) pose = k;
                }
                if (v == "on") {
                    c.body = true;
                } else if (v == "off") {
                    c.body = false;
                } else if (pose >= 0) {
                    c.body = true;
                    c.pose = pose;
                } else {
                    ++c.bad;
                }
            } else if (w == "weapons") {
                std::string v;
                in >> v;
                if (v == "on") {
                    c.weapons = true;
                } else if (v == "off") {
                    c.weapons = false;
                } else {
                    ++c.bad;
                }
            } else if (w == "ragdoll") {
                std::string v;
                in >> v;
                if (v == "on") {
                    c.ragdoll = true;
                } else if (v == "off") {
                    c.ragdoll = false;
                } else {
                    ++c.bad;
                }
            } else if (w == "distance") {
                std::string v;
                char* end = nullptr;
                const long cm = (in >> v) ? std::strtol(v.c_str(), &end, 10) : -1;
                if (end && *end == '\0' && !v.empty() && cm >= kLeastDistanceCm && cm <= kMostDistanceCm) {
                    c.distanceCm = static_cast<int>(cm);
                } else {
                    ++c.bad;
                }
            } else if (w == "wake") {
                std::string v;
                in >> v;
                if (v == "hold") {
                    c.holdWake = true;
                } else if (v == "free") {
                    c.holdWake = false;
                } else {
                    ++c.bad;
                }
            } else {
                ++c.bad;
            }
        }
    }
    return c;
}

inline std::string Describe(const Config& c) {
    if (!c.on) return "off: the spirit start ends on the shore as before";
    char b[768];
    const int pose = c.pose >= 0 && c.pose < kPoseCount ? c.pose : 0;
    std::snprintf(b, sizeof(b),
                  "on: the Samurai page opens %.1f s after the spirit start (create your samurai, then "
                  "Rise); %s; the dead samurai %s%s%s%s; the katana and tanto beside it %s%s",
                  c.delayMs / 1000.0,
                  c.holdWake ? "the wake smoke waits for Rise" : "the wake smoke plays at once (wake free)",
                  c.body ? "lies " : "NOT shown (body off)", c.body ? kPoses[pose].word : "",
                  c.body ? (std::string(" (") + (kPoses[pose].mesh ? kPoses[pose].mesh : "Jin's own model, textured") +
                            ", " + std::to_string(c.distanceCm) + " cm away)")
                               .c_str()
                         : "",
                  c.body && kPoses[pose].mesh == nullptr
                      ? (c.ragdoll ? ", fallen by a ragdoll onto the ground there" : ", laid out (ragdoll off)")
                      : "",
                  c.weapons ? "laid on the ground at Rise (Dropped: pick up or pull)" : "NOT laid (weapons off)",
                  c.test ? "; TEST: once at the first play image of this start, on any save" : "");
    return b;
}

// --- The moment ----------------------------------------------------------------------------------

enum class Stage { Idle, Wait, Asked, Open, Done, GaveUp };

inline const char* StageName(Stage s) {
    switch (s) {
        case Stage::Idle: return "idle";
        case Stage::Wait: return "waiting";
        case Stage::Asked: return "asked";
        case Stage::Open: return "open";
        case Stage::Done: return "done";
        default: return "given up";
    }
}

// What the game side reads at each pass (the control thread, twice a second).
struct Seen {
    uint64_t now = 0;
    bool spiritDone = false;  // storystamp::SpiritStartDone()
    bool play = false;        // a play image (Jin's own camera) within kPlayFreshMs
    bool pageAdded = true;    // the Samurai page is in the menu (ingamemenu::HasPage)
    bool panelShown = false;  // the in-game VR menu is up (ingamemenu::Shown)
    bool pageShown = false;   // on the Samurai page (ingamemenu::PageShown)
    bool pause = true;        // menu_button.txt pause (the world held while the panel is up)
    bool bodySwap = false;    // a Man / Woman choice just made or under way (creator::BodyChanging): the page
                              // closes for it and comes back, and the moment goes on
};

struct Act {
    bool ask = false;   // ingamemenu::OpenPage(kPageSamurai)
    bool loud = false;  // `line` is a failure
    std::string line;   // for the log (empty: nothing)
};

class Moment {
public:
    Stage stage() const { return stage_; }
    int asks() const { return asks_; }
    bool rose() const { return rose_; }
    bool test() const { return test_; }  // the moment running (or last run) is `test`'s
    bool Active() const { return stage_ == Stage::Wait || stage_ == Stage::Asked || stage_ == Stage::Open; }

    // The page shows the line and Rise (asked when its content is made: the page may open before
    // the next pass sees it shown).
    bool WantsRise() const { return stage_ == Stage::Asked || stage_ == Stage::Open; }

    // Rise clicked (the row's handler, then the caller closes the menu). False: no moment open.
    bool Rise() {
        if (!WantsRise()) return false;
        rose_ = true;
        return true;
    }

    // The spirit's wake smoke waits: while the moment runs, and before this side has seen the spirit
    // start done (the wake comes on the game's thread at the very image the flag goes true, up to
    // half a second before the next pass here). Never with the switch off or `wake free`.
    bool HoldsWake(const Config& c) const {
        if (!c.on || !c.holdWake) return false;
        if (Active()) return true;
        return stage_ == Stage::Idle && !lastDone_;
    }

    Act Update(const Config& c, const Seen& s) {
        Act a;
        const bool rise = seen_ && s.spiritDone && !lastDone_;
        const bool fall = !s.spiritDone && lastDone_;
        seen_ = true;
        lastDone_ = s.spiritDone;
        if (!c.on) {
            if (Active()) a.line = std::string("spirit_creator.txt off: the moment (") + StageName(stage_) + ") dropped";
            if (stage_ != Stage::Idle) Reset();
            return a;
        }
        if (fall) {
            const bool was = stage_ != Stage::Idle;
            Reset();
            if (was) a.line = "the title came back: the moment reset (the next new game gets it again)";
            return a;
        }
        if (rise && !Active()) {
            Start(s.now, false);
            std::snprintf(line_, sizeof(line_),
                          "the spirit start is done: the Samurai page opens in %.1f s (create your samurai, then Rise)%s",
                          c.delayMs / 1000.0, c.holdWake ? "; the wake smoke waits for it" : "");
            a.line = line_;
            return a;
        }
        if (c.test && !testUsed_ && !Active() && s.play) {
            testUsed_ = true;
            Start(s.now, true);
            std::snprintf(line_, sizeof(line_),
                          "TEST (spirit_creator.txt test): the Samurai page opens in %.1f s, without the spirit start",
                          c.delayMs / 1000.0);
            a.line = line_;
            return a;
        }
        switch (stage_) {
            case Stage::Wait:
                if (s.now - at_ < c.delayMs) return a;
                if (!s.play) {
                    if (s.now - at_ >= c.delayMs + kMostWaitMs) {
                        return GiveUp(a, "no play view for 60 s after the spirit start: given up (the Samurai page is "
                                         "still in the menu)");
                    }
                    return a;
                }
                if (s.bodySwap) return a;  // a start's own body change first, then the page
                if (!s.pageAdded) {
                    return GiveUp(a, "the Samurai page is not in the in-game VR menu (creator.txt off?): given up");
                }
                return Ask(a, s);
            case Stage::Asked:
                if (s.bodySwap && !s.panelShown) {
                    asked_ = s.now;  // the change's dark load: the ask starts after it
                    return a;
                }
                if (rose_ && !s.panelShown) {
                    // Rise clicked before a pass saw the page shown (passes are half a second apart).
                    stage_ = Stage::Done;
                    std::snprintf(line_, sizeof(line_), "done: Rise clicked %.1f s after asking; the menu closed%s",
                                  (s.now - asked_) / 1000.0, c.holdWake ? "; the wake smoke may play" : "");
                    a.line = line_;
                    return a;
                }
                if (s.pageShown) {
                    stage_ = Stage::Open;
                    opened_ = s.now;
                    std::snprintf(line_, sizeof(line_),
                                  "the Samurai page is up (ask %d, %.1f s after asking): the moment is open", asks_,
                                  (s.now - asked_) / 1000.0);
                    a.line = line_;
                    return a;
                }
                if (s.now - asked_ < kAskMs) return a;
                if (asks_ >= kMostAsks) {
                    std::snprintf(fail_, sizeof(fail_),
                                  "the Samurai page was NOT shown after %d asks: given up (a game menu screen or the "
                                  "VR main menu held the panel?)",
                                  asks_);
                    return GiveUp(a, fail_);
                }
                return Ask(a, s);
            case Stage::Open:
                if (s.panelShown) return a;
                if (s.bodySwap) {
                    if (!swapping_) {
                        swapping_ = true;
                        a.line = rose_ ? "Rise clicked with a body change under way: the moment ends after it"
                                       : "the page closed for a body change: the moment stays open";
                    }
                    return a;
                }
                if (swapping_) {
                    swapping_ = false;
                    if (!rose_) {
                        asks_ = 1;  // not the moment's first ask: nothing is laid again
                        return Ask(a, s);
                    }
                }
                stage_ = Stage::Done;
                std::snprintf(line_, sizeof(line_), "done: the menu closed after %.1f s (%s)%s",
                              (s.now - opened_) / 1000.0,
                              rose_ ? "Rise" : "closed another way: the menu button, or Back then Resume",
                              c.holdWake ? "; the wake smoke may play" : "");
                a.line = line_;
                return a;
            default:
                return a;
        }
    }

private:
    void Reset() {
        const bool seen = seen_, last = lastDone_, test = testUsed_;
        *this = Moment{};
        seen_ = seen;
        lastDone_ = last;
        testUsed_ = test;
    }

    void Start(uint64_t now, bool test) {
        stage_ = Stage::Wait;
        at_ = now;
        asks_ = 0;
        asked_ = opened_ = 0;
        rose_ = false;
        swapping_ = false;
        test_ = test;
    }

    Act Ask(Act a, const Seen& s) {
        stage_ = Stage::Asked;
        ++asks_;
        asked_ = s.now;
        a.ask = true;
        std::snprintf(line_, sizeof(line_), "asking the in-game VR menu for the Samurai page (ask %d of %d)%s; %s",
                      asks_, kMostAsks, test_ ? " (TEST)" : "",
                      s.pause ? "the world held by the menu's pause (the page's near stop while it is shown)"
                              : "the world NOT held: menu_button.txt pause off");
        a.line = line_;
        return a;
    }

    Act GiveUp(Act a, const char* why) {
        stage_ = Stage::GaveUp;
        a.loud = true;
        a.line = why;
        return a;
    }

    Stage stage_ = Stage::Idle;
    bool seen_ = false;      // a pass ran (the first one's flag is no edge)
    bool lastDone_ = false;  // the spirit start's flag at the last pass
    bool testUsed_ = false;
    bool test_ = false;
    bool rose_ = false;
    bool swapping_ = false;  // the page is closed for a body change (Seen::bodySwap)
    int asks_ = 0;
    uint64_t at_ = 0, asked_ = 0, opened_ = 0;
    char line_[320] = {};
    char fail_[200] = {};
};

// --- The page ------------------------------------------------------------------------------------

// The Samurai page's content while the moment is open: the line first (the page's last line goes
// when it would pass kMaxLines) and Rise among the rows (last, or the last one shown in the right
// column when it is full).
inline void Decorate(ingamemenu::PageContent* p) {
    if (!p) return;
    p->lines.insert(p->lines.begin(), kLine);
    if (p->lines.size() > static_cast<size_t>(ingamemenu::kMaxLines)) p->lines.resize(ingamemenu::kMaxLines);
    ingamemenu::PageRow rise;
    rise.id = kRiseRow;
    rise.label = kRiseLabel;
    if (p->side && p->rows.size() >= static_cast<size_t>(ingamemenu::kSideRows)) {
        p->rows.insert(p->rows.begin() + (ingamemenu::kSideRows - 1), rise);
    } else {
        p->rows.push_back(rise);
    }
}

}  // namespace tsv::spiritcreator
