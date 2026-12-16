#pragma once

// The new arts' registration: a STUB (2026-12-16, wave A2 of docs/JUTSU-TREE.md 6.1).
//
// feat/jutsu-signs (wave A1) builds the spell table, the new sign tables and the registration API.
// Until it is merged, the arts built beside it register here, each with ONE call in its own file
// (GofuGame.cpp, HitodamaGame.cpp: `artstub::Table().Register(...)`), and the jutsu's Ask
// (JutsuGame.cpp) asks this table for an effect id it does not know. At the merge the coordinator
// points each art's one call at A1's API and drops this file.
//
// What the stub does not do (A1's table does): the jutsu loadout's gate (an art here always casts),
// jutsu.txt's `cost`/`cooldown` words and `off`, ki.txt's `cost <art>` (each art's own switch file
// has `cost` meanwhile), and the signs (hand_signs.txt needs `spell gofu ...` lines from A1's table).
//
// Pure: no game or Windows code (tests/gofu_selftest.cpp checks the table and the decision).

#include <cstdint>
#include <cstring>
#include <string>

namespace tsv::jutsu::artstub {

inline constexpr int kMostArts = 16;
inline constexpr float kEmpoweredCost = 1.25f;  // Jutsu.h kEmpoweredCost: two hands cost a quarter more
inline constexpr float kSlack = 1e-3f;          // Ki.h kSlack: 0.999 keys is a key

// One art's row. Every text is the player's: gender-neutral ("you", "the onryō").
struct Art {
    const char* id = "";        // hand_signs.txt's effect id: "gofu"
    const char* name = "";      // "Gofu"
    const char* kanji = "";     // UTF-8
    const char* school = "";    // "spirit"
    const char* twoHands = "";  // the doc's two-hand signs: "R-90 L+90"
    const char* oneHand = "";   // the doc's one-hand tips: "back, in"
    const char* says = "";      // one line for the guide
    const wchar_t* file = L"";  // its switch file in the game folder: L"gofu.txt"
    // The XR thread: the cast with `power` (1, or the two-hand power). False: the art refused (it
    // said why, in the log and to the player); nothing is spent.
    bool (*start)(float power) = nullptr;
    // Its cost in Ki now (its switch file's `cost`), and its two-hand power.
    float (*cost)() = nullptr;
    float (*power)() = nullptr;
    // The XR thread, when its switch file changed (or first): `exists` and the text.
    void (*settings)(bool exists, const std::string& text) = nullptr;
    // The camera update (the game's thread, jutsu::GameStep): its running part.
    void (*gameStep)(uintptr_t jin, bool dead, uint64_t now) = nullptr;
};

class Arts {
public:
    // Once per art (at the DLL's static start: no lock, nothing else runs yet). False: no room, an
    // empty id, or the id is there already (the first stays).
    bool Register(const Art& art) {
        if (!art.id || !*art.id || !art.start || count_ >= kMostArts || Find(art.id)) return false;
        rows_[count_++] = art;
        return true;
    }
    const Art* Find(const char* id) const {
        if (!id) return nullptr;
        for (int i = 0; i < count_; ++i) {
            if (std::strcmp(rows_[i].id, id) == 0) return &rows_[i];
        }
        return nullptr;
    }
    const Art* Find(const std::string& id) const { return Find(id.c_str()); }
    int Count() const { return count_; }
    const Art* At(int i) const { return i >= 0 && i < count_ ? &rows_[i] : nullptr; }

private:
    Art rows_[kMostArts];
    int count_ = 0;
};

// The one table (built at its first use: safe from any file's static start).
inline Arts& Table() {
    static Arts arts;
    return arts;
}

// A cast's cost decision (the jutsu gate's Book::Decide for an art without a Spell).
enum class Pay : uint8_t { Ki, Free, NotKnown, Refused };

inline const char* PayName(Pay p) {
    switch (p) {
        case Pay::Ki: return "Ki";
        case Pay::Free: return "free (ki.txt free)";
        case Pay::NotKnown: return "free (the Ki or Resolve was not read)";
        default: return "refused: not enough";
    }
}

struct Decision {
    Pay pay = Pay::Ki;
    float need = 0.0f;  // what it costs (two hands x kEmpoweredCost)
};

inline Decision Decide(float cost, bool empowered, bool free, bool known, float have) {
    Decision d;
    if (!(cost > 0.0f)) cost = 0.0f;
    d.need = cost * (empowered ? kEmpoweredCost : 1.0f);
    if (!(d.need > 0.0f) || free) {
        d.pay = Pay::Free;
    } else if (!known) {
        d.pay = Pay::NotKnown;
    } else if (have + kSlack < d.need) {
        d.pay = Pay::Refused;
    }
    return d;
}

// --- The game side (ArtStub.cpp) -------------------------------------------------------------

// The XR thread (the jutsu's Ask, for an effect id that is no Spell): `*known` whether `id` is a
// registered art. True: cast (and paid). False: refused (never silent: the art's own banner, or
// Ki's), or unknown.
bool Ask(const std::string& id, bool empowered, bool* known);

// The XR thread, once a frame (HeadTracking.cpp ReadJutsu): each art's switch file, once a second;
// its `settings` when it changed.
void ReadSwitches(const std::wstring& dir);

// The camera update (jutsu::GameStep): each art's `gameStep`.
void GameStep(uintptr_t jin, bool dead, uint64_t now);

}  // namespace tsv::jutsu::artstub
