#pragma once

// The training yard's lessons and coach (docs/TRAINING-YARD-RESEARCH.md section 2, tasks 3 and 4;
// the beta gate, 2026-12-14). Pure: no game or Windows code (tests/training_yard_selftest.cpp).
//
// Twelve lessons in a fixed order, the ones that need no enemy first, so the minute the dummies'
// donors take to come is spent learning. Each lesson counts one or two skills; the skills are
// noted where the mod already logs them (one `training::Note(Skill)` line at each site,
// TrainingYardGame.h). Only the current lesson counts. When its counts are reached: a haptic,
// "Done", a tick on the menu page, and the next lesson not yet done.
//
// The wording: each lesson names controls of the launcher's Controls page (launcher/ControlsTable.h,
// its `label` and `how`), so the coach says what the guide and the README say. Player-facing
// text says "you", never he/him/his or the hero's name (Gender-neutral rule; the selftest checks).
//
// The coach's strip is the banner's two-row size (debugpanel::kTwoRowBanner: 2 rows of 48
// letters; the owner, 2026-12-14: "the UI at the bottom needs to be longer and two rows tall to
// see the text"; it was one row of 27). The lesson's tag ("3/12 [1/2]") and its prompt are cut
// at word breaks into rows of at most kCols letters, two rows a card; most lessons fit on one
// card, a longer prompt goes on more, shown one after another (Cards).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "launcher/ControlsTable.h"

namespace tsv::training {

inline constexpr int kCols = 48;  // debugpanel::BannerColumns(kTwoRowBanner) (DebugPanel.h)
inline constexpr int kRows = 2;   // rows a card (kTwoRowBanner.rows)
inline constexpr uint64_t kCardMs = 2600;  // each card this long on the strip
inline constexpr uint64_t kDoneMs = 3000;  // "Done" this long

// The in-game VR menu's Training page (InGameMenu.h kPageTraining, TrainingYardGame.cpp): its
// buttons, one word each (InGameMenu.h OneWord). Start (the yard where you stand) or Leave, Reset
// (the dummies), Sparring (the middle dummy fights you; ticked), Next (": " the next lesson after it).
inline constexpr const char* kRowStart = "Start";
inline constexpr const char* kRowLeave = "Leave";
inline constexpr const char* kRowReset = "Reset";
inline constexpr const char* kRowSparring = "Sparring";
inline constexpr const char* kRowNext = "Next";

enum class Skill : uint8_t {
    None,
    Draw,        // the katana drawn into the hand
    Sheathe,     // put back in the scabbard
    TwoHands,    // the second hand on the hilt
    PullBack,    // a dropped weapon back in the hand (a force pull or a pick-up)
    Crouch,      // a crouch begun
    Ibuki,       // the breath's pose
    Raiken,      // the fists' stance
    Jutsu,       // a spell's sign made (cast or refused for its cost)
    Hit,         // a real hit landed
    Tanto,       // the tanto drawn
    KageKubi,    // a Kage-Kubi kill
    BowRelease,  // an arrow let go
    ArrowHit,    // the far dummy hit (by an arrow: no blade reaches it)
    Gadget,      // a kunai or a bomb thrown
    Block,       // an attack met by the blade
    Parry,       // a perfect parry
    SparWin,     // the sparring partner beaten
    Count
};

inline const char* SkillName(Skill s) {
    switch (s) {
        case Skill::None: return "none";
        case Skill::Draw: return "draw";
        case Skill::Sheathe: return "sheathe";
        case Skill::TwoHands: return "two hands";
        case Skill::PullBack: return "pull back";
        case Skill::Crouch: return "crouch";
        case Skill::Ibuki: return "Ibuki";
        case Skill::Raiken: return "Raiken";
        case Skill::Jutsu: return "hand sign";
        case Skill::Hit: return "hit";
        case Skill::Tanto: return "tanto";
        case Skill::KageKubi: return "Kage-Kubi";
        case Skill::BowRelease: return "arrow let go";
        case Skill::ArrowHit: return "far dummy hit";
        case Skill::Gadget: return "gadget thrown";
        case Skill::Block: return "block";
        case Skill::Parry: return "perfect parry";
        case Skill::SparWin: return "partner beaten";
        default: return "?";
    }
}

// What a lesson counts: `count` notes of skill `a` or skill `b` (None: only `a`). `dummy`: only
// notes on one of the yard's dummies count.
struct Need {
    Skill a = Skill::None;
    Skill b = Skill::None;
    int count = 0;
    bool dummy = false;
};

inline constexpr int kMostNeeds = 2;
inline constexpr int kMostParts = 4;

struct Lesson {
    const char* name;                 // short: "12/12 " and it fit on a card
    const char* parts[kMostParts];    // ControlsTable labels, in the prompt's order (nullptr: no more)
    const char* extra;                // a last sentence of its own (nullptr: none)
    Need needs[kMostNeeds];
    bool wantFar;                     // the far post's dummy is wanted (the bow)
    bool spar;                        // the sparring partner fights back
};

inline constexpr Lesson kLessons[] = {
    {"Draw and sheathe", {"Draw sword", "Sheathe"}, nullptr,
     {{Skill::Draw, Skill::None, 2, false}, {Skill::Sheathe, Skill::None, 2, false}}, false, false},
    {"Two hands", {"Two hands"}, nullptr, {{Skill::TwoHands, Skill::None, 2, false}}, false, false},
    {"Drop and force pull", {"Drop sword", "Force pull"}, nullptr,
     {{Skill::PullBack, Skill::None, 2, false}}, false, false},
    {"Crouch", {"Crouch"}, nullptr, {{Skill::Crouch, Skill::None, 2, false}}, false, false},
    {"Breath and fists", {"Ibuki", "Raiken"},
     "No thumb rest? Rest your thumb on the stick, touched, not pressed.",
     {{Skill::Ibuki, Skill::Raiken, 2, false}}, false, false},
    {"Hand signs", {nullptr},
     "Seal: palms together at your chest, grips and triggers held. Then tip one hand forward or back.",
     {{Skill::Jutsu, Skill::None, 1, false}}, false, false},
    {"Swing and hit", {"Light attack", "Stab"}, "Hit a dummy 5 times. Swing through it.",
     {{Skill::Hit, Skill::None, 5, false}}, false, false},
    {"Tanto and Kage-Kubi", {"Draw tanto", "Kage-Kubi"}, "Kage-Kubi a dummy.",
     {{Skill::Tanto, Skill::None, 1, false}, {Skill::KageKubi, Skill::None, 1, false}}, false, false},
    {"Bow", {"Take bow", "Take arrow", "Draw bow", "Shoot"}, "Shoot 3 arrows. Hit the far dummy.",
     {{Skill::BowRelease, Skill::None, 3, false}, {Skill::ArrowHit, Skill::None, 1, true}}, true, false},
    {"Gadgets", {"Kunai", "Sticky bomb"}, "Throw 2.", {{Skill::Gadget, Skill::None, 2, false}}, false, false},
    {"Block and parry", {"Block", "Perfect parry"}, "The middle dummy attacks you now.",
     {{Skill::Block, Skill::None, 3, false}, {Skill::Parry, Skill::None, 1, false}}, false, true},
    {"Spar", {nullptr}, "Fight the middle dummy. It comes back when beaten. You cannot die here.",
     {{Skill::SparWin, Skill::None, 1, false}}, false, true},
};
inline constexpr int kLessonCount = static_cast<int>(sizeof(kLessons) / sizeof(kLessons[0]));

inline int NeedCount(const Lesson& l) {
    int n = 0;
    while (n < kMostNeeds && l.needs[n].count > 0) ++n;
    return n;
}

// --- The wording ------------------------------------------------------------------------------

// A ControlsTable row's text as plain ASCII (its letters are ASCII; anything else becomes '?').
inline std::string Narrow(const wchar_t* w) {
    std::string out;
    for (; w && *w; ++w) out += *w < 128 ? static_cast<char>(*w) : '?';
    return out;
}

// The `how` of the ControlsTable row labelled `label`; empty when there is none.
inline std::string HowOf(const char* label) {
    if (!label) return {};
    for (int i = 0; i < controls::kControlCount; ++i) {
        if (Narrow(controls::kControls[i].label) == label) return Narrow(controls::kControls[i].how);
    }
    return {};
}

// "Draw sword: grip the hilt, pull. Sheathe: slide the blade in, let go." and the extra.
inline std::string Prompt(int lesson) {
    if (lesson < 0 || lesson >= kLessonCount) return {};
    const Lesson& l = kLessons[lesson];
    std::string out;
    for (int p = 0; p < kMostParts && l.parts[p]; ++p) {
        std::string how = HowOf(l.parts[p]);
        if (!how.empty() && how[0] >= 'A' && how[0] <= 'Z' && !(how.size() > 1 && how[1] >= 'A' && how[1] <= 'Z')) {
            how[0] = static_cast<char>(how[0] - 'A' + 'a');
        }
        if (!out.empty()) out += ' ';
        out += std::string(l.parts[p]) + ": " + how + ".";
    }
    if (l.extra) {
        if (!out.empty()) out += ' ';
        out += l.extra;
    }
    return out;
}

// `text` cut at spaces into lines of at most `cols` letters (a longer word is cut where it must).
inline std::vector<std::string> Wrap(const std::string& text, size_t cols) {
    std::vector<std::string> out;
    std::string line;
    size_t at = 0;
    while (at < text.size()) {
        while (at < text.size() && text[at] == ' ') ++at;
        size_t end = text.find(' ', at);
        if (end == std::string::npos) end = text.size();
        std::string word = text.substr(at, end - at);
        at = end;
        if (word.empty()) continue;
        while (word.size() > cols) {
            if (!line.empty()) {
                out.push_back(line);
                line.clear();
            }
            out.push_back(word.substr(0, cols));
            word = word.substr(cols);
        }
        if (line.empty()) {
            line = word;
        } else if (line.size() + 1 + word.size() <= cols) {
            line += ' ' + word;
        } else {
            out.push_back(line);
            line = word;
        }
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

// Whether player-facing `text` is in "you" wording: no he, him, his, himself or the hero's name.
inline bool GenderNeutral(const std::string& text) {
    static const char* const kWords[] = {"he", "him", "his", "himself", "jin", "she", "her", "hers"};
    std::string word;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char c = i < text.size() ? text[i] : ' ';
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (letter) {
            word += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            continue;
        }
        for (const char* w : kWords) {
            if (word == w) return false;
        }
        word.clear();
    }
    return true;
}

// --- The coach --------------------------------------------------------------------------------

enum class Event : uint8_t { None, Counted, LessonDone, AllDone };

class Coach {
public:
    // A new session's ticks: none done, the first lesson.
    void Reset() { *this = Coach(); }

    // A note of `s` (`dummy`: on one of the yard's dummies). Only the current lesson counts.
    Event Note(Skill s, bool dummy) {
        if (s == Skill::None || s >= Skill::Count || allDone()) return Event::None;
        const Lesson& l = kLessons[current_];
        bool counted = false;
        for (int n = 0; n < NeedCount(l); ++n) {
            const Need& need = l.needs[n];
            if (s != need.a && !(need.b != Skill::None && s == need.b)) continue;
            if (need.dummy && !dummy) continue;
            if (got_[n] >= need.count) continue;
            ++got_[n];
            counted = true;
            break;
        }
        if (!counted) return Event::None;
        if (!LessonMet()) return Event::Counted;
        done_[current_] = true;
        ++finished_;
        lastDone_ = current_;
        if (allDone()) return Event::AllDone;
        GoTo(NextOpen(current_));
        return Event::LessonDone;
    }

    // The menu page's Next lesson: the next one, done or not (around the end to the first).
    void Next() { GoTo((current_ + 1) % kLessonCount); }
    // A lesson picked: it is the current one, its counts from 0.
    void Select(int lesson) {
        if (lesson >= 0 && lesson < kLessonCount) GoTo(lesson);
    }

    int current() const { return current_; }
    const Lesson& lesson() const { return kLessons[current_]; }
    bool done(int lesson) const { return lesson >= 0 && lesson < kLessonCount && done_[lesson]; }
    int doneCount() const {
        int n = 0;
        for (bool d : done_) n += d ? 1 : 0;
        return n;
    }
    bool allDone() const { return doneCount() == kLessonCount; }
    int got(int need) const { return need >= 0 && need < kMostNeeds ? got_[need] : 0; }
    int lastDone() const { return lastDone_; }

    // The counts so far against the counts needed (all the lesson's needs together).
    int gotAll() const {
        int n = 0;
        for (int i = 0; i < NeedCount(lesson()); ++i) n += got_[i];
        return n;
    }
    int needAll() const {
        int n = 0;
        for (int i = 0; i < NeedCount(lesson()); ++i) n += lesson().needs[i].count;
        return n;
    }

    // The far post and the sparring partner, as the current lesson wants them.
    bool wantsFar() const { return !allDone() && lesson().wantFar; }
    bool wantsSpar() const { return !allDone() && lesson().spar; }

    // "3/12 Crouch 1/2": the strip's first card (always at most kCols).
    std::string Header() const {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%d/%d %s %d/%d", current_ + 1, kLessonCount, lesson().name, gotAll(),
                      needAll());
        std::string s = buf;
        if (s.size() > static_cast<size_t>(kCols)) {
            std::snprintf(buf, sizeof(buf), "%d/%d %s", current_ + 1, kLessonCount, lesson().name);
            s = buf;
        }
        return s.substr(0, kCols);
    }

    // "3/12 [1/2]": the lesson's number and its counts, in front of the prompt on the strip.
    std::string Tag() const {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d/%d [%d/%d]", current_ + 1, kLessonCount, gotAll(), needAll());
        return buf;
    }

    // The strip's cards for the current lesson: the tag and the prompt cut into rows of at most
    // kCols letters, kRows rows a card ('\n' between them).
    std::vector<std::string> Cards() const {
        const std::vector<std::string> rows = Wrap(Tag() + " " + Prompt(current_), kCols);
        std::vector<std::string> out;
        for (size_t i = 0; i < rows.size(); i += kRows) {
            std::string card = rows[i];
            for (size_t k = 1; k < static_cast<size_t>(kRows) && i + k < rows.size(); ++k) card += "\n" + rows[i + k];
            out.push_back(card);
        }
        return out;
    }

    // The menu page's line of ticks: "Done: 1 2 4 (3 of 12)" or "Done: none yet (0 of 12)".
    std::string DoneLine() const {
        std::string s = "Done:";
        for (int i = 0; i < kLessonCount; ++i) {
            if (done_[i]) s += " " + std::to_string(i + 1);
        }
        if (!doneCount()) s += " none yet";
        return s + " (" + std::to_string(doneCount()) + " of " + std::to_string(kLessonCount) + ")";
    }

private:
    bool LessonMet() const {
        for (int n = 0; n < NeedCount(lesson()); ++n) {
            if (got_[n] < lesson().needs[n].count) return false;
        }
        return true;
    }
    int NextOpen(int from) const {
        for (int k = 1; k <= kLessonCount; ++k) {
            const int i = (from + k) % kLessonCount;
            if (!done_[i]) return i;
        }
        return from;
    }
    void GoTo(int lesson) {
        current_ = lesson;
        for (int& g : got_) g = 0;
    }

    int current_ = 0;
    int got_[kMostNeeds] = {};
    bool done_[kLessonCount] = {};
    int finished_ = 0;
    int lastDone_ = -1;
};

}  // namespace tsv::training
