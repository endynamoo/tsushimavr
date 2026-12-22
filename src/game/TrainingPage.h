#pragma once

// The in-game VR menu's Training page (InGameMenu.h kPageTraining; TrainingYardGame.cpp fills In):
// docs/VR-MENU-QUALITY.md brought it to the other pages' look. The lesson is the page's hero (its
// picture, its name, "2 of 12" and how far it is beside it); under it the lesson's prompt, wrapped to
// the page, the lessons done and the yard's state, a picture each; the rows in the right column:
// Start or Leave, Reset, Sparring (ticked) and Next (ticked when that lesson is done; the lesson
// it goes to is a line). Every button one word (InGameMenu.h OneWord). Pure: menu_ink_selftest draws
// it, training_yard_selftest checks it.

#include <string>
#include <vector>

#include "game/InGameMenu.h"
#include "game/TrainingYard.h"

namespace tsv::training {

// A lesson's picture (game/MenuArt.h): what the lesson has the hands do.
inline const char* LessonIcon(int lesson) {
    static constexpr const char* kIcons[] = {"katana", "katana", "drop",    "kakure", "fist", "clap",
                                             "dummy",  "tanto",  "bow",     "gadgets", "spar", "spar"};
    static_assert(sizeof(kIcons) / sizeof(kIcons[0]) == static_cast<size_t>(kLessonCount), "a picture a lesson");
    return lesson >= 0 && lesson < kLessonCount ? kIcons[lesson] : "dummy";
}

// What the page shows (TrainingYardGame.cpp Page reads it from the yard and the coach).
struct PageIn {
    bool running = false;   // the yard is up
    bool active = false;    // it is starting
    int dummiesUp = 0;
    int lesson = 0;         // the current lesson (0 the first)
    int got = 0, need = 0;  // its counts
    std::string doneLine;   // Coach::DoneLine
    bool nextDone = false;  // the lesson after it is done
    bool sparring = false;  // the middle dummy fights back
};

// The prompt's lines on the page (a line's letters at most; the page's lines are about 52 wide).
inline constexpr size_t kPageCols = 52;
inline constexpr size_t kPromptLines = 3;

inline ingamemenu::PageContent Page(const PageIn& in) {
    ingamemenu::PageContent c;
    c.title = "Training yard";
    c.side = true;
    const int lesson = in.lesson >= 0 && in.lesson < kLessonCount ? in.lesson : 0;
    // The hero: the lesson.
    c.hero = true;
    c.art = LessonIcon(lesson);
    c.artCaption = kLessons[lesson].name;
    c.artNote = std::to_string(lesson + 1) + " of " + std::to_string(kLessonCount);
    c.artSub = in.need > 0 && in.got >= in.need ? std::string("Done")
                                                : std::to_string(in.got) + " of " + std::to_string(in.need) + " so far";
    c.lines.push_back("Lesson " + std::to_string(lesson + 1) + " of " + std::to_string(kLessonCount) + ": " +
                      kLessons[lesson].name + " (" + std::to_string(in.got) + " of " + std::to_string(in.need) + ")");
    // The prompt, whole when it fits in kPromptLines (else its last line ends "...").
    std::vector<std::string> prompt = Wrap(Prompt(lesson), kPageCols);
    if (prompt.size() > kPromptLines) {
        prompt.resize(kPromptLines);
        prompt.back() += " ...";
    }
    for (size_t i = 0; i < prompt.size(); ++i) {
        c.lines.push_back(prompt[i]);
        if (i == 0) ingamemenu::SetLineIcon(&c, c.lines.size() - 1, "guide");
    }
    c.lines.push_back(in.doneLine);
    ingamemenu::SetLineIcon(&c, c.lines.size() - 1, "done");
    const int next = (lesson + 1) % kLessonCount;
    c.lines.push_back(std::string("Next lesson: ") + std::to_string(next + 1) + " " + kLessons[next].name +
                      (in.nextDone ? " (done)" : ""));
    ingamemenu::SetLineIcon(&c, c.lines.size() - 1, "next");
    char line[160];
    if (in.running) {
        std::snprintf(line, sizeof(line), "Running: %d dumm%s up. You cannot die here, and ammo is not used up.",
                      in.dummiesUp, in.dummiesUp == 1 ? "y" : "ies");
    } else if (in.active) {
        std::snprintf(line, sizeof(line), "Starting where you stand...");
    } else {
        std::snprintf(line, sizeof(line), "Start makes the yard here; dummies need enemies near.");
    }
    c.lines.push_back(line);
    ingamemenu::SetLineIcon(&c, c.lines.size() - 1, in.running || in.active ? "dummy" : "start");
    c.rows.push_back({in.running || in.active ? "leave" : "start", in.running || in.active ? kRowLeave : kRowStart, true, false,
                      false});
    c.rows.push_back({"reset", kRowReset, in.running, false, false});  // the dummies
    c.rows.push_back({"spar", kRowSparring, true, true, in.sparring});
    c.rows.push_back({"next", kRowNext, true, true, in.nextDone});
    return c;
}

}  // namespace tsv::training
