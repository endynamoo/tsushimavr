#pragma once

// What became of a group the mod asked the game for (SpawnZonesGame.h AskGroup): for the follower probe and
// the followers. The probe's first run (bout 411, 2026-12-28 09:47 to 09:55) had two friendly groups "placed"
// and nobody there, and could not say why. By the log's own counts the travellers' group had started 6 or 7
// rosters and the camp's about 15 (`oni: ... rosters started in one` 116 to 124 over the travellers and one
// group of dead, whose rosters are 1 or 2), and overrun refused nobody meanwhile (`peds 461 refused` before
// and after). So people were wanted, and somebody else said no, or they came and were not seen.
//
// This follows one group from the swap on:
//   the game's spawn of it (OniGroupsGame.cpp's two hooks round the instantiate): made, or nothing
//   its rosters: those started inside that spawn, or of the same instance record later ([object+0x38])
//   each roster's wanted members (its data's entries) and the answer to each at the roster's start
//     (+0xB4A973's MaySpawn): yes, no by the game, by overrun's `peds`, by the Oni rules
//   and, looked at later: members in the list, those with a person, those alive
//
// Pure: no game memory, no clock. The game side is GroupWatchGame.cpp. Tested by tests/craft_bank_selftest.cpp.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::groupwatch {

enum class Said : uint8_t { Yes, Game, Overrun, Oni };

struct Roster {
    uintptr_t roster = 0;
    int wanted = 0;                // its data's entries
    int yes = 0, byGame = 0, byOverrun = 0, byOni = 0;
    uint64_t gameNo = 0;           // the first kind the game itself said no to
    bool ended = false;
    // As last looked at (the game side):
    bool tracked = false;          // in the mod's list of rosters (IntroHorde.h RosterList), where donors are looked for
    int members = 0, persons = 0, alive = 0;
    int Asked() const { return yes + byGame + byOverrun + byOni; }
};

struct Sum {
    int rosters = 0, ended = 0, untracked = 0;
    int wanted = 0, yes = 0, byGame = 0, byOverrun = 0, byOni = 0, notAsked = 0;
    int members = 0, persons = 0, alive = 0;
};

class Watch {
public:
    static constexpr int kMost = 64;            // rosters kept (a hostage scene has 41, bout 410)
    static constexpr float kSameSpotCm = 500.0f;
    static constexpr uint64_t kSpawnMs = 3000;  // the swap and the spawn are one step of the manager
    enum class Made : uint8_t { None, Waiting, Nothing, Yes };

    // The game's draw was given the group asked for, at `at`.
    void Expect(int encounter, const float at[3], uint64_t now) {
        *this = Watch();
        encounter_ = encounter;
        for (int k = 0; k < 3; ++k) at_[k] = at[k];
        since_ = now;
        made_ = Made::Waiting;
    }
    bool On() const { return made_ != Made::None; }
    int encounter() const { return encounter_; }
    Made made() const { return made_; }
    const float* at() const { return at_; }

    // A systemic spawn begins at `at`: whether it is the group's.
    bool Begins(const float at[3], uint64_t now) const {
        return made_ == Made::Waiting && now - since_ <= kSpawnMs && std::hypot(at[0] - at_[0], at[1] - at_[1]) <= kSameSpotCm;
    }
    // It is over: `root` what it made (0: nothing), `instance` its record.
    void Over(uintptr_t root, uintptr_t instance) {
        made_ = root ? Made::Yes : Made::Nothing;
        instance_ = instance;
    }
    // A roster starts, `inside` the group's own spawn or of its instance. False: another's.
    bool Start(uintptr_t roster, uintptr_t instance, int wanted, bool inside) {
        if (!On() || !roster || !(inside || (instance_ && instance == instance_))) return false;
        Roster* r = Find(roster);
        if (!r) {
            if (count_ >= kMost) {
                ++over_;
                return false;
            }
            r = &at2_[count_++];
        }
        *r = Roster{};
        r->roster = roster;
        r->wanted = wanted < 0 ? 0 : wanted;
        return true;
    }
    void Answer(uintptr_t roster, uint64_t kind, Said s) {
        Roster* r = Find(roster);
        if (!r || r->ended) return;
        if (s == Said::Yes) ++r->yes;
        if (s == Said::Overrun) ++r->byOverrun;
        if (s == Said::Oni) ++r->byOni;
        if (s == Said::Game) {
            ++r->byGame;
            if (!r->gameNo) r->gameNo = kind;
        }
    }
    void Ended(uintptr_t roster) {
        if (Roster* r = Find(roster)) r->ended = true;
    }
    int count() const { return count_; }
    int over() const { return over_; }
    Roster& operator[](int i) { return at2_[i]; }
    const Roster& operator[](int i) const { return at2_[i]; }

    Sum Total() const {
        Sum s;
        for (int i = 0; i < count_; ++i) {
            const Roster& r = at2_[i];
            ++s.rosters;
            s.ended += r.ended;
            s.untracked += !r.ended && !r.tracked;
            s.wanted += r.wanted;
            s.yes += r.yes;
            s.byGame += r.byGame;
            s.byOverrun += r.byOverrun;
            s.byOni += r.byOni;
            s.notAsked += r.wanted > r.Asked() ? r.wanted - r.Asked() : 0;
            if (r.ended) continue;
            s.members += r.members;
            s.persons += r.persons;
            s.alive += r.alive;
        }
        return s;
    }

private:
    Roster* Find(uintptr_t roster) {
        for (int i = 0; i < count_; ++i) {
            if (roster && at2_[i].roster == roster) return &at2_[i];
        }
        return nullptr;
    }
    int encounter_ = -1;
    float at_[3] = {};
    uint64_t since_ = 0;
    uintptr_t instance_ = 0;
    Made made_ = Made::None;
    Roster at2_[kMost];
    int count_ = 0, over_ = 0;
};

// Why there is nobody, in one clause: the first thing that explains it.
inline const char* WhyNobody(Watch::Made made, const Sum& s) {
    if (made == Watch::Made::Waiting) return "the game never spawned it after the swap";
    if (made == Watch::Made::Nothing) return "the game's spawn of it made nothing";
    if (s.alive > 0) return "somebody of it IS alive";
    if (s.rosters == 0) return "it was made, and no roster of it started";
    if (s.wanted == 0) return "its rosters want nobody";
    if (s.yes == 0) {
        if (s.byGame >= s.byOverrun && s.byGame > 0) return "the game's own spawn manager refused everyone";
        if (s.byOverrun > 0) return "overrun refused everyone";
        if (s.byOni > 0) return "the Oni rules refused everyone";
        return "its rosters never asked for anyone";
    }
    if (s.ended == s.rosters) return "its rosters have ended";
    if (s.persons == 0) return "members were made, and none has a person";
    return "everyone of it is dead";
}

inline std::string SumText(Watch::Made made, const Sum& s) {
    char b[420];
    std::snprintf(b, sizeof(b),
                  "%d roster(s) started, %d ended since, %d not in the mod's list; %d member(s) wanted: %d allowed, %d refused by the "
                  "game's spawn manager, %d by overrun, %d by the Oni rules, %d never asked; now %d member(s), %d with a person, %d "
                  "alive: %s",
                  s.rosters, s.ended, s.untracked, s.wanted, s.yes, s.byGame, s.byOverrun, s.byOni, s.notAsked, s.members, s.persons,
                  s.alive, WhyNobody(made, s));
    return b;
}

}  // namespace tsv::groupwatch
