#pragma once

// corpse_probe.txt: when, and by what, the game takes a dead person away (docs/CORPSE-LIFETIME.md,
// 2026-12-22). READ ONLY: nothing of the game's is written. The rules are here, tested by
// tests/corpse_probe_selftest.cpp; CorpseProbeGame.cpp reads the game and asks these.
//
// Why: slicing a body (docs/BODY-PIECES.md) needs his model and his joints (the palette) for as
// long as the pieces lie there, and the game frees both whenever it takes him out of the world.
// Every way out ends in one function (+0x849E30, then vtable +0x130 = +0x698720), which the mod
// already hooks (debug/AllFoes.h): at its first instruction he is still whole. The probe says who
// called it (the game's own stack), and which of the deciding fields changed first.
//
// Everything below: the exe v1053.9.1110.1020 [static] unless marked.

#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/DeathProbe.h"  // NextWord, NumberWord, kLifeState, kPalette, kPlace

namespace tsv::corpseprobe {

inline constexpr char kName[] = "corpse probe";

// --- A person ---------------------------------------------------------------------------------------
inline constexpr uintptr_t kFlags = 0xE2;        // byte: 1 hidden (may go at once), 8 ended, 0x10 ending
inline constexpr uintptr_t kDeferRule = 0x690;   // int: 0 out of view only, 1 in view too when crowded, 2 never
inline constexpr uintptr_t kLifeChanged = 0x3E00;  // int: the clock when his life state last changed
inline constexpr uintptr_t kQueueOwner = 0x30;   // -> +0x38: the thing the cleanup's second list holds
inline constexpr uintptr_t kQueueThing = 0x38;
inline constexpr uintptr_t kMember = 0x3E90;     // his member (a place in a group)
inline constexpr uintptr_t kMemberRoster = 0x28;
inline constexpr uintptr_t kMemberPerson = 0x70;
inline constexpr uintptr_t kMemberState = 0xA4;  // 3 dead
inline constexpr uintptr_t kRosterEncounter = 0x250;
inline constexpr int32_t kDead = 3;

// --- His encounter ----------------------------------------------------------------------------------
inline constexpr uintptr_t kDeferAfter = 0x690;    // float s dead: queued then (FLT_MAX: never)
inline constexpr uintptr_t kForceAfter = 0x694;    // float s dead: taken then, in view or not
inline constexpr uintptr_t kState = 0x708;         // 2 in play, 1 everyone at once, 0 / -1 everyone queued
inline constexpr uintptr_t kDirector = 0x710;
inline constexpr uintptr_t kDirectorState = 0x88;  // 3: the dead timeouts count although the place is live

// --- The world ---------------------------------------------------------------------------------------
inline constexpr uint32_t kCleanup = 0x14AFE10;  // the cleanup: two lists {entries, count} at +0 and +0x18
inline constexpr uint32_t kLists[2] = {0x00, 0x18};
inline constexpr int kEntrySize = 0x10;            // {thing, deadline int +8, distance float +0xC}
inline constexpr int kMostEntries = 4096;          // a sane count, else the list is not read
inline constexpr uint32_t kClock = 0x149EDF4;      // int, 1440 a second
inline constexpr double kPerSecond = 1440.0;
inline constexpr uint32_t kPaused = 0x17B5028;     // int: not 0, neither list is worked through
inline constexpr uint32_t kPeople = 0x14AF428;     // int: characters in the game's own list
inline constexpr int kCrowd = 35;                  // more than this: rule 1 lets go in view, 3 s past the deadline
inline constexpr uint32_t kCamera = 0x1EF09D0;     // -> the game's camera, its place at +0x130
inline constexpr uintptr_t kCameraPlace = 0x130;

// The code those offsets were read from. All must be as here, else the probe does not run: on
// another build it would read other fields and give a wrong answer.
struct Code {
    uint32_t rva;
    int size;
    uint8_t bytes[12];
    const char* what;
};
inline constexpr Code kCode[] = {
    {0x710F84, 7, {0x83, 0x3D, 0x9D, 0x40, 0x0A, 0x01, 0x00}, "the cleanup's pause"},
    {0x710FA2, 6, {0x8B, 0x3D, 0x4C, 0xDE, 0xD8, 0x00}, "the cleanup's clock"},
    {0x70F9E8, 12, {0x8B, 0x83, 0x90, 0x06, 0x00, 0x00, 0x48, 0x8B, 0xF3, 0x83, 0xF8, 0x02}, "his own rule"},
    {0x70F9FF, 7, {0x83, 0x3D, 0x22, 0xFA, 0xD9, 0x00, 0x23}, "the crowd"},
    {0xB94828, 7, {0xF6, 0x81, 0xE2, 0x00, 0x00, 0x00, 0x10}, "his flags"},
    {0x8CAD93, 7, {0x83, 0xBE, 0xFC, 0x3D, 0x00, 0x00, 0x03}, "his life state"},
    {0x8CADFC, 8, {0x41, 0x0F, 0x2F, 0x97, 0x94, 0x06, 0x00, 0x00}, "the forced dead timeout"},
    {0x8CAE0B, 8, {0x41, 0x0F, 0x2F, 0x97, 0x90, 0x06, 0x00, 0x00}, "the queued dead timeout"},
    {0x8CAE2C, 7, {0x4C, 0x8B, 0x05, 0xF5, 0x4F, 0xBE, 0x00}, "the cleanup's second list"},
};
inline constexpr int kCodes = static_cast<int>(sizeof(kCode) / sizeof(kCode[0]));

// --- The switch ----------------------------------------------------------------------------------------
struct Config {
    bool on = false;
    float range = 3000.0f;  // cm: deaths this near the player are followed
    float every = 5.0f;     // s between a body's lines while nothing changes (never under 1)
    bool operator==(const Config&) const = default;
};
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    size_t at = 0;
    std::string word;
    while (deathprobe::NextWord(text, &at, &word)) {
        std::string value;
        float v = 0.0f;
        if (word == "off") {
            c.on = false;
        } else if (word == "range") {
            if (deathprobe::NextWord(text, &at, &value) && deathprobe::NumberWord(value, 5.0f, 200.0f, &v)) c.range = v * 100.0f;
        } else if (word == "every") {
            if (deathprobe::NextWord(text, &at, &value) && deathprobe::NumberWord(value, 1.0f, 60.0f, &v)) c.every = v;
        }
    }
    return c;
}

// --- What is read -----------------------------------------------------------------------------------------
struct World {
    int32_t clock = 0;
    int32_t paused = 0;
    int32_t people = 0;
    bool camera = false;
    float cameraAt[3] = {};
};
struct Fields {
    int32_t life = -1;
    int32_t lifeChanged = 0;
    int32_t rule = 0;
    uint8_t flags = 0;
    bool palette = false;
    float at[3] = {};
    bool member = false;  // his member, group and encounter read, and the member still names him
    int32_t memberState = -1;
    int32_t state = 0;
    int32_t director = -1;
    float deferAfter = 0.0f;
    float forceAfter = 0.0f;
    int list = 0;  // the cleanup's list he is in: 0 none, 1 or 2
    int32_t deadline = 0;
    float distance = 0.0f;  // cm: from the camera, before he may go
};

inline float SecondsBetween(int32_t from, int32_t to) {
    return static_cast<float>((static_cast<double>(to) - static_cast<double>(from)) / kPerSecond);
}
// A timeout the encounter has: FLT_MAX is the game's "never", and nonsense is no timeout.
inline bool HasTimeout(float s) { return std::isfinite(s) && s >= 0.0f && s < 1.0e6f; }

inline float FromCamera(const World& w, const Fields& f) {  // cm, NAN unknown
    if (!w.camera) return NAN;
    float d = 0.0f;
    for (int i = 0; i < 3; ++i) d += (w.cameraAt[i] - f.at[i]) * (w.cameraAt[i] - f.at[i]);
    return std::sqrt(d);
}

// --- Why he is still there -------------------------------------------------------------------------------
enum class Stay {
    Leaving,      // the game has ended him
    Hidden,       // hidden: the cleanup may take him at once
    NotQueued,    // nothing has asked for him to go
    Kept,         // queued, but his own rule says never
    Paused,       // queued, but the cleanup is paused
    Early,        // queued, his time has not come
    Near,         // queued, too near the camera
    InView,       // queued and far enough: only the view, or somebody carrying him, keeps him
    Crowded,      // rule 1 and a crowd: he may go in plain view
};
inline Stay Judge(const World& w, const Fields& f) {
    if (f.flags & 0x18) return Stay::Leaving;
    if (!f.list) return Stay::NotQueued;
    if (w.paused) return Stay::Paused;
    if (f.deadline > w.clock) return Stay::Early;
    if (f.flags & 1) return Stay::Hidden;
    if (f.rule == 2) return Stay::Kept;
    if (f.rule == 1 && w.people > kCrowd && SecondsBetween(f.deadline, w.clock) > 3.0f) return Stay::Crowded;
    const float d = FromCamera(w, f);
    if (std::isfinite(d) && d < f.distance) return Stay::Near;
    return Stay::InView;
}
inline const char* StayText(Stay s) {
    switch (s) {
        case Stay::Leaving: return "the game is ending him";
        case Stay::Hidden: return "queued and hidden: he goes at the next look";
        case Stay::NotQueued: return "not queued: nothing asks for him";
        case Stay::Kept: return "queued, but his own rule says never";
        case Stay::Paused: return "queued, but the cleanup is paused";
        case Stay::Early: return "queued, his time has not come";
        case Stay::Near: return "queued, too near the camera to go";
        case Stay::InView: return "queued and far enough: only the view keeps him";
        case Stay::Crowded: return "queued in a crowd: he may go in plain view";
    }
    return "?";
}

// --- What changed, in order ----------------------------------------------------------------------------
enum class What : uint8_t { Rule, Hidden, Ending, Palette, Queued, Unqueued, State, Director, Timeouts, Member, MemberState, Paused, Far };
inline const char* WhatText(What w) {
    switch (w) {
        case What::Rule: return "his own rule";
        case What::Hidden: return "hidden";
        case What::Ending: return "ending";
        case What::Palette: return "his joints (the palette)";
        case What::Queued: return "queued for the cleanup";
        case What::Unqueued: return "out of the queue";
        case What::State: return "his encounter's state";
        case What::Director: return "its director's state";
        case What::Timeouts: return "its dead timeouts";
        case What::Member: return "his place in the group";
        case What::MemberState: return "his member's state";
        case What::Paused: return "the cleanup's pause";
        case What::Far: return "far enough from the camera";
    }
    return "?";
}
struct Change {
    What what = What::Rule;
    float at = 0.0f;  // s after his death
    int32_t from = 0, to = 0;
};
// The first kFirst are kept whatever follows (the question is what came first), and the newest.
class History {
public:
    static constexpr int kFirst = 7;
    void Note(What what, float at, int32_t from, int32_t to) {
        const Change c{what, at, from, to};
        if (count_ < kFirst) first_[count_] = c;
        last_ = c;
        ++count_;
    }
    int Count() const { return count_; }
    int Kept() const { return count_ < kFirst ? count_ : kFirst; }
    const Change& At(int i) const { return first_[i]; }
    const Change& Last() const { return last_; }

private:
    Change first_[kFirst];
    Change last_;
    int count_ = 0;
};
inline bool FarEnough(const World& w, const Fields& f) {
    const float d = FromCamera(w, f);
    return f.list != 0 && std::isfinite(d) && d >= f.distance;
}
// Notes every deciding field that differs, in the order the game acts on them (the group's before
// the queue, the queue before him), so that of two found in one look the cause comes first.
inline int Compare(const World& w0, const Fields& a, const World& w1, const Fields& b, float at, History* h) {
    const int before = h->Count();
    if (a.member != b.member) h->Note(What::Member, at, a.member, b.member);
    if (a.member && b.member) {
        if (a.director != b.director) h->Note(What::Director, at, a.director, b.director);
        if (a.state != b.state) h->Note(What::State, at, a.state, b.state);
        if (a.deferAfter != b.deferAfter || a.forceAfter != b.forceAfter) h->Note(What::Timeouts, at, 0, 1);
        if (a.memberState != b.memberState) h->Note(What::MemberState, at, a.memberState, b.memberState);
    }
    if (a.rule != b.rule) h->Note(What::Rule, at, a.rule, b.rule);
    if ((w0.paused != 0) != (w1.paused != 0)) h->Note(What::Paused, at, w0.paused, w1.paused);
    if ((a.flags ^ b.flags) & 1) h->Note(What::Hidden, at, a.flags & 1, b.flags & 1);
    if (a.list != b.list) h->Note(b.list ? What::Queued : What::Unqueued, at, a.list, b.list);
    if (b.list && FarEnough(w0, a) != FarEnough(w1, b)) h->Note(What::Far, at, FarEnough(w0, a), FarEnough(w1, b));
    if ((a.flags ^ b.flags) & 0x18) h->Note(What::Ending, at, a.flags, b.flags);
    if (a.palette != b.palette) h->Note(What::Palette, at, a.palette, b.palette);
    return h->Count() - before;
}

// --- Who took him ----------------------------------------------------------------------------------------
// The functions on the game's stack as he is taken out of the world (each one's start).
enum class Cause { NoNotice, Unknown, Unload, ForcedTimeout, Cleanup, Encounter, Group, Mod };
inline constexpr uint32_t kEndEntity = 0x849E30;
inline constexpr int kMostFrames = 16;
// The outermost reason wins: an unload ends encounters, which end their groups, which end him.
inline Cause CauseOf(const uint32_t* fn, int n) {
    static constexpr struct {
        uint32_t fn;
        Cause cause;
    } kKnown[] = {
        {0x9A0450, Cause::Unload},         // the world's root entities ended (+0x9A0AA4)
        {0x710F60, Cause::Cleanup},        // the cleanup's tick
        {0x8CAD00, Cause::ForcedTimeout},  // the encounter's own look at its dead (+0x8CAE5E)
        {0xB4AE80, Cause::Group},          // the group's own end
        {0x8C0F10, Cause::Encounter},      // the encounter's state set
    };
    if (n <= 0) return Cause::Unknown;
    for (const auto& k : kKnown) {
        for (int i = 0; i < n; ++i) {
            if (fn[i] == k.fn) return k.cause;
        }
    }
    // The stack is followed while it is in the game: one that stops at the entity's end was called
    // from outside it, and only the mod does that (SpawnSystem's group end).
    return fn[n - 1] == kEndEntity ? Cause::Mod : Cause::Unknown;
}
inline const char* CauseText(Cause c) {
    switch (c) {
        case Cause::NoNotice: return "found gone (no notice came)";
        case Cause::Unknown: return "taken by a caller not known yet (its stack follows)";
        case Cause::Unload: return "the world was unloaded (a reload, a travel or a load)";
        case Cause::ForcedTimeout: return "his encounter's own dead timeout (in view or not)";
        case Cause::Cleanup: return "the game's cleanup (queued, far enough and out of view)";
        case Cause::Encounter: return "his encounter was put away at once";
        case Cause::Group: return "his group ended";
        case Cause::Mod: return "the mod ended him with his group (SpawnSystem)";
    }
    return "?";
}

// --- The lines ----------------------------------------------------------------------------------------------
// Appends at `*at` in `out`, never past `size` (a cut line, not a fault).
inline void Add(char* out, size_t size, size_t* at, const char* format, ...) {
    if (*at + 1 >= size) return;
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(out + *at, size - *at, format, args);
    va_end(args);
    if (n > 0) *at = *at + static_cast<size_t>(n) < size ? *at + static_cast<size_t>(n) : size - 1;
}
inline void AddTimeout(char* out, size_t size, size_t* at, float s) {
    if (HasTimeout(s)) {
        Add(out, size, at, "%.0f s", static_cast<double>(s));
    } else {
        Add(out, size, at, "never");
    }
}
// "rule 0, not queued: ...; encounter state 2, director 1, dead timeouts queued never forced never; ..."
inline void DescribeFields(const World& w, const Fields& f, char* out, size_t size) {
    size_t at = 0;
    if (!size) return;
    out[0] = 0;
    const float d = FromCamera(w, f);
    Add(out, size, &at, "%.1f m from the camera; %s", static_cast<double>(d / 100.0f), StayText(Judge(w, f)));
    if (f.list) {
        Add(out, size, &at, " (list %d, due %.1f s ago, goes past %.0f m)", f.list,
            static_cast<double>(SecondsBetween(f.deadline, w.clock)), static_cast<double>(f.distance / 100.0f));
    }
    Add(out, size, &at, "; rule %d, flags %02X", f.rule, static_cast<unsigned>(f.flags));
    if (f.member) {
        Add(out, size, &at, "; encounter state %d, director %d, its dead queued after ", f.state, f.director);
        AddTimeout(out, size, &at, f.deferAfter);
        Add(out, size, &at, ", forced after ");
        AddTimeout(out, size, &at, f.forceAfter);
        Add(out, size, &at, ", member state %d", f.memberState);
    } else {
        Add(out, size, &at, "; no group");
    }
    Add(out, size, &at, "; %d characters%s", w.people, w.paused ? ", the cleanup PAUSED" : "");
}
inline void DescribeHistory(const History& h, char* out, size_t size) {
    size_t at = 0;
    if (!size) return;
    out[0] = 0;
    if (!h.Count()) {
        Add(out, size, &at, "nothing changed first");
        return;
    }
    for (int i = 0; i < h.Kept(); ++i) {
        const Change& c = h.At(i);
        Add(out, size, &at, "%s%s at %.1f s (%d to %d)", i ? ", then " : "changed first: ", WhatText(c.what),
            static_cast<double>(c.at), c.from, c.to);
    }
    if (h.Count() > h.Kept()) {
        Add(out, size, &at, ", then %d more, the last %s at %.1f s", h.Count() - h.Kept(), WhatText(h.Last().what),
            static_cast<double>(h.Last().at));
    }
}

// --- When a body's line is due ---------------------------------------------------------------------------
// At most once a second a body: at once when something changed, else every `every` s.
inline bool LineDue(double now, double last, bool changed, float every) {
    const double since = now - last;
    if (since < 1.0) return false;
    return changed || since >= static_cast<double>(every);
}

}  // namespace tsv::corpseprobe
