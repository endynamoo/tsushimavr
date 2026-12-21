// Offline checks for the training yard's lessons and coach (src/game/TrainingYard.h): the twelve
// lessons and their wording (from launcher/ControlsTable.h, "you" wording, cut to the strip's
// 27 letters), the coach's counts, ticks and order, and what each lesson asks of the yard.
//
//   build\bin\training_yard_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/TrainingPage.h"
#include "game/TrainingYard.h"

namespace tr = tsv::training;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

void TestTable() {
    Check("table: twelve lessons", tr::kLessonCount == 12);
    bool needs = true, labels = true, names = true;
    for (int i = 0; i < tr::kLessonCount; ++i) {
        const tr::Lesson& l = tr::kLessons[i];
        if (tr::NeedCount(l) < 1) needs = false;
        for (int p = 0; p < tr::kMostParts && l.parts[p]; ++p) {
            if (tr::HowOf(l.parts[p]).empty()) {
                labels = false;
                std::printf("  no ControlsTable row \"%s\" (lesson %d)\n", l.parts[p], i + 1);
            }
        }
        if (std::string("12/12 ").size() + std::string(l.name).size() > static_cast<size_t>(tr::kCols)) names = false;
    }
    Check("table: every lesson counts something", needs);
    Check("table: every part is a row of the Controls page (its wording)", labels);
    Check("table: every name fits the strip with its number", names);
    // Every skill a site notes belongs to a lesson.
    for (int k = 1; k < static_cast<int>(tr::Skill::Count); ++k) {
        bool found = false;
        for (const tr::Lesson& l : tr::kLessons) {
            for (int n = 0; n < tr::NeedCount(l); ++n) {
                found = found || l.needs[n].a == static_cast<tr::Skill>(k) || l.needs[n].b == static_cast<tr::Skill>(k);
            }
        }
        if (!found) std::printf("  skill %s is in no lesson\n", tr::SkillName(static_cast<tr::Skill>(k)));
        Check("table: each skill is in a lesson", found);
    }
    Check("table: the bow wants the far post", tr::kLessons[8].wantFar && !tr::kLessons[0].wantFar);
    Check("table: block and parry, and spar, want the partner",
          tr::kLessons[10].spar && tr::kLessons[11].spar && !tr::kLessons[6].spar);
    Check("table: the lessons with no enemy come first",
          !tr::kLessons[0].spar && !tr::kLessons[5].wantFar && tr::kLessons[6].needs[0].a == tr::Skill::Hit);
}

void TestWording() {
    Check("words: the draw's prompt from the Controls page",
          tr::Prompt(0) == "Draw sword: grip the hilt, pull. Sheathe: slide the blade in, let go.");
    Check("words: Ibuki and Raiken say the stick rest for PSVR2",
          tr::Prompt(4).find("thumb on the stick") != std::string::npos);
    Check("words: a lesson with no part has its own sentence", !tr::Prompt(5).empty() && !tr::Prompt(11).empty());
    Check("words: out of range: empty", tr::Prompt(-1).empty() && tr::Prompt(12).empty());
    bool neutral = true, fits = true;
    int oneCard = 0;
    for (int i = 0; i < tr::kLessonCount; ++i) {
        const std::string p = tr::Prompt(i);
        if (!tr::GenderNeutral(p) || !tr::GenderNeutral(tr::kLessons[i].name)) {
            neutral = false;
            std::printf("  lesson %d not in you wording: %s\n", i + 1, p.c_str());
        }
        tr::Coach c;
        c.Select(i);
        const std::vector<std::string> cards = c.Cards();
        if (cards.size() == 1) ++oneCard;
        for (const std::string& card : cards) {
            // Up to kRows rows, each at most kCols letters, '\n' between them.
            size_t rows = 0, at = 0;
            bool ok = !card.empty();
            while (ok && at <= card.size()) {
                size_t end = card.find('\n', at);
                if (end == std::string::npos) end = card.size();
                ok = end > at && end - at <= static_cast<size_t>(tr::kCols);
                ++rows;
                at = end + 1;
            }
            if (!ok || rows > static_cast<size_t>(tr::kRows)) {
                fits = false;
                std::printf("  card \"%s\" (%zu rows)\n", card.c_str(), rows);
            }
        }
    }
    Check("words: every prompt in you wording (no he, his, him, Jin)", neutral);
    Check("words: every card fits the strip (2 rows of 48 letters)", fits);
    // The owner, 2026-12-14: "longer and two rows tall to see the text": most lessons whole on
    // one card (7 of 12 at 48 letters; at 27 letters, one row, none were).
    Check("words: most lessons on one card", oneCard * 2 > tr::kLessonCount);
    Check("neutral: he, his, him, Jin caught", !tr::GenderNeutral("he draws") && !tr::GenderNeutral("Grip his hilt") &&
                                                  !tr::GenderNeutral("give him") && !tr::GenderNeutral("Jin's sword") &&
                                                  !tr::GenderNeutral("Jin."));
    Check("neutral: words that only hold them pass", tr::GenderNeutral("Then the hilt there, this other one"));
    const auto w = tr::Wrap("one two three four", 9);
    Check("wrap: at spaces", w.size() == 3 && w[0] == "one two" && w[1] == "three" && w[2] == "four");
    const auto w2 = tr::Wrap("one two three four", 10);
    Check("wrap: as many words as fit", w2.size() == 2 && w2[1] == "three four");
    const auto longWord = tr::Wrap("abcdefghijkl", 5);
    Check("wrap: a long word cut", longWord.size() == 3 && longWord[0] == "abcde" && longWord[2] == "kl");
    Check("wrap: empty", tr::Wrap("   ", 5).empty());
}

void TestCoach() {
    tr::Coach c;
    Check("coach: the first lesson", c.current() == 0 && c.doneCount() == 0 && !c.allDone());
    Check("coach: the header", c.Header() == "1/12 Draw and sheathe 0/4");
    Check("coach: the tag", c.Tag() == "1/12 [0/4]");
    {
        const std::vector<std::string> cards = c.Cards();
        Check("coach: the first lesson on one card, two rows",
              cards.size() == 1 &&
                  cards[0] == "1/12 [0/4] Draw sword: grip the hilt, pull.\nSheathe: slide the blade in, let go.");
        tr::Coach bow;
        bow.Select(8);  // the bow's prompt is the longest: more cards, shown one after another
        Check("coach: a long prompt on more cards", bow.Cards().size() >= 2 && bow.Cards()[0].rfind("9/12 [0/4] ", 0) == 0);
    }
    Check("coach: another lesson's skill does not count", c.Note(tr::Skill::Crouch, false) == tr::Event::None);
    Check("coach: none never counts", c.Note(tr::Skill::None, false) == tr::Event::None);
    Check("coach: a draw counts", c.Note(tr::Skill::Draw, false) == tr::Event::Counted && c.got(0) == 1);
    Check("coach: a second draw", c.Note(tr::Skill::Draw, false) == tr::Event::Counted && c.got(0) == 2);
    Check("coach: a third draw is not needed", c.Note(tr::Skill::Draw, false) == tr::Event::None);
    Check("coach: a sheathe", c.Note(tr::Skill::Sheathe, false) == tr::Event::Counted && c.gotAll() == 3);
    Check("coach: the second sheathe: done", c.Note(tr::Skill::Sheathe, false) == tr::Event::LessonDone);
    Check("coach: ticked, and the next lesson", c.done(0) && c.current() == 1 && c.got(0) == 0 && c.lastDone() == 0);
    Check("coach: the ticks line", c.DoneLine() == "Done: 1 (1 of 12)");
    // Either skill: Raiken counts for the breath lesson (PSVR2 has no Ibuki without a thumb rest).
    c.Select(4);
    Check("coach: picked", c.current() == 4);
    c.Note(tr::Skill::Raiken, false);
    Check("coach: Raiken or Ibuki", c.Note(tr::Skill::Raiken, false) == tr::Event::LessonDone && c.done(4));
    Check("coach: after a picked lesson, the next not done", c.current() == 5);
    // A dummy's note: the far dummy's hit.
    c.Select(8);
    Check("coach: the bow wants the far post", c.wantsFar() && !c.wantsSpar());
    c.Note(tr::Skill::BowRelease, false);
    c.Note(tr::Skill::BowRelease, false);
    c.Note(tr::Skill::BowRelease, false);
    Check("coach: an arrow hit not on a dummy does not count", c.Note(tr::Skill::ArrowHit, false) == tr::Event::None);
    Check("coach: on the far dummy it does", c.Note(tr::Skill::ArrowHit, true) == tr::Event::LessonDone);
    c.Select(10);
    Check("coach: block and parry want the partner", c.wantsSpar() && !c.wantsFar());
    // Next goes round, done or not.
    c.Select(11);
    c.Next();
    Check("coach: next goes round to the first", c.current() == 0);
    // Every lesson done.
    tr::Coach all;
    tr::Event last = tr::Event::None;
    for (int i = 0; i < tr::kLessonCount; ++i) {
        all.Select(i);
        const tr::Lesson& l = tr::kLessons[i];
        for (int n = 0; n < tr::NeedCount(l); ++n) {
            for (int k = 0; k < l.needs[n].count; ++k) last = all.Note(l.needs[n].a, true);
        }
    }
    Check("coach: every lesson done", all.allDone() && last == tr::Event::AllDone && all.doneCount() == 12);
    Check("coach: all done: nothing more counts, nothing wanted",
          all.Note(tr::Skill::Draw, false) == tr::Event::None && !all.wantsFar() && !all.wantsSpar());
    all.Reset();
    Check("coach: a reset", all.doneCount() == 0 && all.current() == 0);
}

}  // namespace

// The menu's Training page (TrainingPage.h; docs/VR-MENU-QUALITY.md): the lesson as its hero, a picture
// for every lesson, one-word buttons, "you" wording, the lines under the hero fitting above Back.
void TestPage() {
    namespace ig = tsv::ingamemenu;
    bool pictures = true, words = true, oneWord = true, fits = true, nextDone = true;
    for (int l = 0; l < tr::kLessonCount; ++l) {
        tr::PageIn in;
        in.lesson = l;
        in.need = 3;
        in.got = 1;
        in.doneLine = "Done: none yet (0 of 12)";
        in.nextDone = l % 2 == 0;
        const ig::PageContent p = tr::Page(in);
        pictures = pictures && p.hero && p.side && !p.art.empty() && p.artCaption == tr::kLessons[l].name;
        for (const std::string& line : p.lines) words = words && tr::GenderNeutral(line);
        for (const ig::PageRow& r : p.rows) oneWord = oneWord && ig::OneWord(r.label);
        const ig::GridPlan plan = ig::PlanOf(p, true);
        fits = fits && plan.hero && plan.shown.size() + 1 == p.lines.size() &&
               plan.linesTop + static_cast<int>(plan.shown.size()) * ig::kLineH <= ig::kGridBottom;
        nextDone = nextDone && p.rows.back().id == "next" && p.rows.back().ticked == in.nextDone;
    }
    Check("page: every lesson its hero, its name beside it", pictures);
    Check("page: you wording", words);
    Check("page: one word a button", oneWord);
    Check("page: every line shown, above Back", fits);
    Check("page: Next ticked when that lesson is done", nextDone);
    tr::PageIn running;
    running.running = true;
    running.dummiesUp = 3;
    const ig::PageContent r = tr::Page(running);
    Check("page: running: Leave, Reset lit", r.rows[0].id == "leave" && r.rows[0].label == "Leave" && r.rows[1].enabled);
}

int main() {
    TestTable();
    TestWording();
    TestCoach();
    TestPage();
    std::printf("training_yard_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
