#pragma once

// Her voice: how the samurai creator's Sounds row pairs with the body (docs/FEMALE-SAMURAI.md
// section 3.2 and stage 5; the owner, 2026-12-18: "We will probably need a vrik body of a female
// samurai so the voice can match"). Pure, no game or Windows code; tested by
// heroine_data_selftest. Wired 2026-12-18 (docs/FEMALE-SAMURAI.md 7.5): the creator's body change
// (HeroineLooks.h ChangeBody) gives the Sounds default; the voice hook (HeroVoiceGame.cpp) runs
// the Masako probe with creator.txt `masako_probe`.
//
// The rule:
//   - With her body the Sounds row defaults to the Hunter's voice, `yuna`: the only female voice
//     of the four Legends class voices (the exe's table +0x1208500: shimura, yuna, ishikawa,
//     ryuzo), whose efforts already play in story through the creator's voice hook (logs of
//     2026-12-18: b_exert_combat_damage~yuna and nine more lines found and played).
//   - The default is given once, when the body becomes hers and the row is on "none": a "none"
//     chosen after that stays (silence is a choice), and so does any class.
//   - The owner, 2026-12-18 (playing as her): "Make it so if you pick woman body the hunter voice is
//     the default voice so it matches but players can change it if they want." So CHOOSING her (the
//     Body row's Woman, or creator.txt's `body heroine` edited while the game runs) gives the
//     Hunter's voice WHATEVER the row was on, once per choice (SoundsAfterChoice); a pick after
//     that stays. Choosing the Man again gives back the pick from before her, if the Hunter's voice
//     it gave is still the pick (the player did not change it since; in this run only), else the
//     player's pick stays. The model worn changing (each start passes through his model once:
//     the first load refuses hers) is no choice: only the "none" rule above then.
//   - Every class stays offered with her body (the player decides); the page names the class,
//     never a gender. Masako (a samurai lady of the story) is the second candidate: offered only
//     after a probe proves her effort lines; until then the probe below only logs.
//   - Before a woman ships, the hero's own voice must never play (the 8 effort lines of his that
//     leak today with a class or silence chosen): stage 0, HeroVoiceGame.cpp.
//
// The Masako probe (creator.txt word `masako_probe`, log only): each time the game asks for one
// of the hero's effort lines below, the voice hook asks the line resolver once more for the same
// line with the speaker `masako`, throws the answer away, and logs whether a file was found. Once
// a line, then a summary when every line was asked. It never changes what plays.

#include <cstdint>
#include <string>
#include <string_view>

#include "game/HeroVoice.h"
#include "game/HeroineView.h"

namespace tsv::heroine {

// The Sounds row's options (SamuraiCreator.h kSounds, HeroVoice.h kClassSpeakers): 0 none,
// 1 Samurai (shimura), 2 Hunter (yuna), 3 Ronin (ishikawa), 4 Assassin (ryuzo).
inline constexpr int kSoundsNone = 0;
inline constexpr int kSoundsHunter = 2;
inline constexpr const char* kHunterSpeaker = "yuna";

namespace detail {
inline constexpr bool Same(const char* a, const char* b) {
    for (; *a && *b; ++a, ++b) {
        if (*a != *b) return false;
    }
    return *a == *b;
}
}  // namespace detail
static_assert(detail::Same(herovoice::kClassSpeakers[kSoundsHunter], kHunterSpeaker),
              "the Hunter's class voice is yuna (HeroVoice.h kClassSpeakers)");

// The female class voices among the options (the Hunter's only): for the log.
inline bool FemaleVoice(int option) { return option == kSoundsHunter; }

// The Sounds row's default for a body with nothing chosen yet.
inline int DefaultSounds(Body body) { return body == Body::Heroine ? kSoundsHunter : kSoundsNone; }

// Whether `option` of the Sounds row is offered with `body`: every class on both bodies.
inline bool Offered(Body body, int option) {
    (void)body;
    return option >= 0 && option < herovoice::kClassCount;
}

// The Sounds pick after the body changes from `from` to `to`: becoming hers with the row on none
// gives the Hunter's voice; everything else stays as chosen.
inline int SoundsAfterBodyChange(Body from, Body to, int pick) {
    if (from != Body::Heroine && to == Body::Heroine && pick == kSoundsNone) return kSoundsHunter;
    return pick;
}

// The choice's memory (SoundsAfterChoice), one per run: the pick before her, and the one given.
struct SoundsMemory {
    int before = -1;
    int given = -1;
};

// The Sounds pick when the body CHOSEN becomes hers (`toHer`) or his: hers, the Hunter's voice
// whatever `pick` was (kept in `m`); his, the pick from before hers if the Hunter's voice given is
// still `pick`, else `pick`. Call only on a change of the choice.
inline int SoundsAfterChoice(bool toHer, int pick, SoundsMemory* m) {
    if (toHer) {
        m->before = pick;
        m->given = kSoundsHunter;
        return kSoundsHunter;
    }
    const int back = m->given >= 0 && pick == m->given && m->before >= 0 ? m->before : pick;
    *m = SoundsMemory{};
    return back;
}

// --- The Masako probe (log only) --------------------------------------------------------------

inline constexpr const char* kProbeWord = "masako_probe";
inline constexpr const char* kMasakoSpeaker = "masako";
inline constexpr uint64_t kMasakoHash = herovoice::NameHash("masako");

// The hero's effort lines the probe asks for (docs/FEMALE-SAMURAI.md 3.1): the 9 the Hunter's
// voice answered in today's logs, then the 8 that leaked in his voice.
inline constexpr const char* kEffortLines[] = {
    "b_exert_combat_damage",      "b_exert_land_soft",          "b_exert_land_hard",
    "b_exert_combat_sword_block", "b_exert_jump_light",         "b_exert_combat_dodge",
    "b_exert_death",              "b_exert_combat_swing_light", "b_exert_combat_swing_light_injured",
    "b_exert_combat_dying",       "b_exert_combat_dash",        "b_exert_combat_kill",
    "b_exert_combat_kick_injured", "b_exert_combat_swing_double", "b_exert_land_hard_injured",
    "b_exert_bite_damage",        "b_exert_assassination_struggle_quiet",
};
inline constexpr int kEffortLineCount = static_cast<int>(sizeof(kEffortLines) / sizeof(kEffortLines[0]));
inline constexpr int kYunaAnswered = 9;  // the first 9 above

// The index of an effort line by its name hash (the resolver's line argument), or -1.
inline int EffortLineOf(uint64_t lineHash) {
    for (int i = 0; i < kEffortLineCount; ++i) {
        if (herovoice::NameHash(kEffortLines[i]) == lineHash) return i;
    }
    return -1;
}

// The resolver's found file ("<line>~<speaker>+<take>") is one of hers: its speaker is `masako`.
// The resolver's one-speaker fallback can answer a line only the hero has with his file
// (`~hero`) whatever the speaker asked: that is not hers.
inline bool MasakoFile(std::string_view found) {
    const size_t at = found.find('~');
    if (at == std::string_view::npos) return false;
    const std::string_view rest = found.substr(at + 1);
    return rest.substr(0, rest.find('+')) == kMasakoSpeaker;
}

// creator.txt asks for the probe: a line whose first word is `masako_probe` ('#' a comment).
inline bool ProbeAsked(std::string_view text) {
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string_view::npos) end = text.size();
        std::string_view line = text.substr(at, end - at);
        const size_t hash = line.find('#');
        if (hash != std::string_view::npos) line = line.substr(0, hash);
        size_t i = 0;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
        size_t j = i;
        while (j < line.size() && line[j] != ' ' && line[j] != '\t' && line[j] != '\r') ++j;
        std::string word(line.substr(i, j - i));
        for (char& c : word) c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        if (word == kProbeWord) return true;
        at = end + 1;
    }
    return false;
}

// What the probe has seen this session.
class MasakoProbe {
public:
    // Whether line `index` still wants asking (once a session).
    bool Wants(int index) const { return index >= 0 && index < kEffortLineCount && !asked_[index]; }

    // The resolver's answer for `<line>~masako`; returns the log line for it ("" if already asked).
    // The summary follows once every line was asked (Summary()).
    std::string Note(int index, bool found) {
        if (!Wants(index)) return std::string();
        asked_[index] = true;
        found_[index] = found;
        return std::string("heroine voice: probe: ") + kEffortLines[index] + "~" + kMasakoSpeaker + ": " +
               (found ? "FOUND (a file of hers)" : "not found") + " (" + std::to_string(Asked()) + " of " +
               std::to_string(kEffortLineCount) + " lines asked; log only, nothing played)";
    }

    int Asked() const {
        int n = 0;
        for (bool a : asked_) n += a ? 1 : 0;
        return n;
    }
    int Found() const {
        int n = 0;
        for (int i = 0; i < kEffortLineCount; ++i) n += asked_[i] && found_[i] ? 1 : 0;
        return n;
    }
    bool Done() const { return Asked() == kEffortLineCount; }

    // One line: how many of the asked lines she has, and the verdict for the Sounds row.
    std::string Summary() const {
        const int asked = Asked(), found = Found();
        std::string verdict;
        if (!Done()) {
            verdict = "not every line asked yet";
        } else if (found >= kYunaAnswered) {
            verdict = "she has as many as the Hunter's voice: Masako can be offered";
        } else {
            verdict = "fewer than the Hunter's voice: not offered";
        }
        return "heroine voice: probe: masako has " + std::to_string(found) + " of " + std::to_string(asked) +
               " effort line(s) asked (the Hunter's voice answered " + std::to_string(kYunaAnswered) + " of " +
               std::to_string(kEffortLineCount) + "): " + verdict;
    }

private:
    bool asked_[kEffortLineCount] = {};
    bool found_[kEffortLineCount] = {};
};

}  // namespace tsv::heroine
