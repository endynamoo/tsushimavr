#pragma once

// The arts registered at each stage of the jutsu tree's merge, for the selftests (JutsuArts.h): the
// eight spells of 2026-12-17 (four of them stand-ins: JutsuGame.cpp's own registrations), and those
// with any of the new arts' own code beside them.

#include <initializer_list>

#include "game/JutsuArts.h"

namespace testarts {

inline bool Cast(const tsv::jutsu::CastIn&) { return true; }

// As JutsuGame.cpp registers them (the same ids, the same four stand-ins).
inline tsv::jutsu::Registry Today() {
    tsv::jutsu::Registry r;
    for (const char* id : {"ghost_host", "genjutsu", "kanashibari", "guide"}) r.Add({.id = id, .cast = Cast});
    for (const char* id : {"urami", "sumigakure", "ikazuchi", "tsukumo"}) {
        r.Add({.id = id, .cast = Cast, .interim = true, .what = "the old spell"});
    }
    return r;
}

// Today's, with these arts' own code registered too.
inline tsv::jutsu::Registry With(std::initializer_list<const char*> ids) {
    tsv::jutsu::Registry r = Today();
    for (const char* id : ids) r.Add({.id = id, .cast = Cast});
    return r;
}

// Every art of the table.
inline tsv::jutsu::Registry Full() {
    tsv::jutsu::Registry r;
    for (const tsv::jutsu::SpellInfo& row : tsv::jutsu::kSpellTable) r.Add({.id = row.id, .cast = Cast});
    return r;
}

}  // namespace testarts
