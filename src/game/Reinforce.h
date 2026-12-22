#pragma once

// The relief director (docs/MACRO-LOOP.md 3.2 and 8, WP3): organic waves at a contested place,
// replacing the fixed timers. The owner, 2026-12-18: "we need to make it so the waves are the
// fortresses come organically and it's about killing the enemy fast and not dying."
//
//   1. No alarm means no relief. Until the place's alarm reaches Alarmed (2), only its own
//      garrison is there: a solo stealth clear is possible. An assassination stays unscaled
//      (ki_levels: "a stealth kill always kills"), and a quiet kill adds no heat (Heat.h).
//   2. The relief clock starts at the first Alarmed (or heat >= start_heat): the first relief after
//      delay - heat/2 s (at least `least` s, plus the Swift perk), then one every `gap` s while heat
//      >= gap_heat, at most 1 + the fort level waves. A wave due while the alarm is down waits.
//   3. A wave's size: 2 + fort + ceil(party weight / 2) + floor(heat / 25), at most `per_wave`, and
//      at most `most` in one attempt (and the spawn system's own cap for the members made).
//   4. Where it comes from, in order (Split): a) the nearest held places within `held` m, their
//      encounters alarmed (the game's own people walk in); b) members added to the place's own
//      rosters, out of view; c) members added to a roster `far_near`..`far` m out on the side away
//      from the samurai's approach, then alarmed. The kinds are always the donor roster's own.
//   5. When the place falls: the verdicts (Judge) Unseen (nobody SPOTTED the samurai), Swift (it
//      fell before the first relief arrived) and Unbroken (no death in the attempt). Relief arrives
//      when its first member appears in the world, or the first of a pulled place's people stands in
//      the contested one (NoteAppeared, PulledRosters), not on a timer.
//
// For the territory package (WP1, FortressReact.h): ArrivalAlarm is the alarm a dug-in place
// raises when the samurai comes near (level 2: Normal, so stealth stays possible; level 3:
// Alarmed), and ReinforceGame.h Directs() is the hand-off flag: the fixed waves step aside.
//
// Pure: no game or Windows code; Tick, Split and Judge allocate nothing (reinforce_selftest).

#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>

#include "game/Heat.h"

namespace tsv::reinforce {

inline constexpr int kAlarmed = 2;   // the game's encounter alarm: 0 inactive, 1 normal, 2, 3
inline constexpr int kCritical = 3;
inline constexpr int kMostFort = 3;
inline constexpr int kMostPerWave = 16;
inline constexpr int kMostPerAttempt = 40;

struct Settings {
    bool on = false;
    bool probe = false;           // heat and the decisions logged; nothing alarmed or made
    float delayS = 60.0f;         // the first relief: delay - heat/2 ...
    float leastS = 25.0f;         // ... at least this
    float gapS = 40.0f;           // then one wave this often ...
    float gapHeat = 30.0f;        // ... while heat is at least this
    float startHeat = 50.0f;      // heat this high starts the clock without the alarm
    // No longer used (2026-12-21): relief arrives when its first member appears (NoteAppeared). A
    // timer counted it as arrived in bout 407 although no relief body ever appeared, and the player
    // lost Swift for nothing. Still read so old reinforce.txt files parse.
    float arriveS = 15.0f;
    float fallM = 80.0f;          // relief farther than this from the place when it falls turns back
    int perWave = 8;
    int most = 20;                // relief in one attempt
    float heldM = 300.0f;         // a) held places this near the contested one are pulled
    float farNearM = 60.0f;       // c) the far donor's band from the place
    float farM = 150.0f;
    bool pull = true;             // a)
    bool add = true;              // b)
    bool farOn = true;            // c)
    bool bodies = true;           // b) and c) make members (more_enemies.txt `person` ships on)
    // Off by default (2026-12-18, the merge with WP1): the territory part shows the one fall banner
    // with the verdicts (TerritoryGame); `banner` shows this one too.
    bool banner = false;          // the verdicts' banner
    heat::Weights weights;
};

inline float ClampF(float v, float lo, float hi) {
    if (!std::isfinite(v)) return lo;
    return v < lo ? lo : (v > hi ? hi : v);
}
inline int ClampI(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// reinforce.txt: words, any order, `#` starts a comment, case-blind. An empty file is on with the
// defaults; `off` turns it off. Words: off, probe, delay <s>, least <s>, gap <s>, gap_heat <n>,
// start_heat <n>, arrive <s>, fall <m>, per_wave <n>, most <n>, held <m>, far_near <m>, far <m>, no_pull,
// no_add, no_far, no_bodies, no_banner, heat <input> <value> (Heat.h SetWeight's names).
// `bad`: words not understood (counted).
inline Settings Parse(const std::string& text, bool present, int* bad = nullptr) {
    Settings s;
    s.on = present;
    int unknown = 0;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        std::istringstream words(line);
        std::string w;
        while (words >> w) {
            const auto num = [&](float lo, float hi, float* out) {
                float v = 0.0f;
                if (words >> v && std::isfinite(v)) {
                    *out = ClampF(v, lo, hi);
                } else {
                    ++unknown;  // the word and its bad value count once
                    words.clear();
                    std::string skip;
                    words >> skip;
                }
            };
            const auto count = [&](int lo, int hi, int* out) {
                int v = 0;
                if (words >> v) {
                    *out = ClampI(v, lo, hi);
                } else {
                    ++unknown;
                    words.clear();
                    std::string skip;
                    words >> skip;
                }
            };
            if (w == "on") s.on = true;
            else if (w == "off") s.on = false;
            else if (w == "probe") s.probe = true;
            else if (w == "delay") num(5.0f, 600.0f, &s.delayS);
            else if (w == "least") num(0.0f, 600.0f, &s.leastS);
            else if (w == "gap") num(5.0f, 600.0f, &s.gapS);
            else if (w == "gap_heat") num(0.0f, 100.0f, &s.gapHeat);
            else if (w == "start_heat") num(1.0f, 100.0f, &s.startHeat);
            else if (w == "arrive") num(0.0f, 120.0f, &s.arriveS);
            else if (w == "fall") num(20.0f, 300.0f, &s.fallM);
            else if (w == "per_wave") count(1, kMostPerWave, &s.perWave);
            else if (w == "most") count(1, kMostPerAttempt, &s.most);
            else if (w == "held") num(0.0f, 1000.0f, &s.heldM);
            else if (w == "far_near") num(20.0f, 300.0f, &s.farNearM);
            else if (w == "far") num(30.0f, 400.0f, &s.farM);
            else if (w == "no_pull") s.pull = false;
            else if (w == "no_add") s.add = false;
            else if (w == "no_far") s.farOn = false;
            else if (w == "no_bodies") s.bodies = false;
            else if (w == "no_banner") s.banner = false;
            else if (w == "banner") s.banner = true;
            else if (w == "heat") {
                std::string name;
                float v = 0.0f;
                if (!(words >> name >> v) || !heat::SetWeight(&s.weights, name.c_str(), v)) {
                    ++unknown;
                    words.clear();
                }
            } else {
                ++unknown;
            }
        }
    }
    if (s.farNearM > s.farM) s.farNearM = s.farM;
    if (bad) *bad = unknown;
    return s;
}

// --- The clock and the sizes ----------------------------------------------------------------------

// The first relief's delay (s): delay - heat/2, at least `least`, plus the Swift perk's seconds.
inline float FirstDelayS(float heatNow, float swiftS, const Settings& s) {
    float d = s.delayS - ClampF(heatNow, 0.0f, heat::kMost) / 2.0f;
    if (d < s.leastS) d = s.leastS;
    return d + ClampF(swiftS, 0.0f, 60.0f);
}

// At most 1 + the fort level waves (a Stronghold: 4).
inline int MaxWaves(int fort) { return 1 + ClampI(fort, 0, kMostFort); }

// 2 + fort + ceil(party weight / 2) + floor(heat / 25), at most per_wave and what is left of most.
inline int WaveSize(int fort, int partyWeight, float heatNow, const Settings& s, int sentSoFar) {
    const int pw = partyWeight > 0 ? partyWeight : 0;
    int n = 2 + ClampI(fort, 0, kMostFort) + (pw + 1) / 2 +
            static_cast<int>(std::floor(ClampF(heatNow, 0.0f, heat::kMost) / 25.0f));
    if (n > s.perWave) n = s.perWave;
    const int left = s.most - (sentSoFar > 0 ? sentSoFar : 0);
    if (n > left) n = left;
    return n > 0 ? n : 0;
}

// The alarm a dug-in place raises as the samurai comes near (for FortressReact, WP1;
// docs/MACRO-LOOP.md 8): level 2 only Normal (1), so a level-2 place can still be crept through;
// level 3 (a Stronghold) Alarmed (2); below 2 nothing (-1).
inline int ArrivalAlarm(int fort) {
    if (fort >= 3) return kAlarmed;
    if (fort == 2) return 1;
    return -1;
}

// --- The alarm, held steady -----------------------------------------------------------------------
//
// The place's alarm as read (FortressGame.h AlarmNear, every 0.5 s) is not what the director acts
// on: a change counts only once it has held. Bouts 405 and 407 (2026-12-20): right after a load the
// read went 1 -> 2 -> 1 within 0.5 s, three times ("its alarm 1 -> 2 (alarmed)" at 18:30:55.459,
// "2 -> 1 (normal)" at 18:30:55.963). It was the game's own value: fortress_react's "a stronghold:
// alarmed on sight" writes 2 (RaiseAlarmNear), and the game puts it back to 1 at once while nobody
// in the camp is aware of the samurai. Each flap still added 15 heat and started the relief clock.
// A real alarm holds for tens of seconds (bout 405: 2 from 18:21:00 to 18:23:11).
//
//   - between levels under Alarmed (-1, 0, 1) at once: nothing acts on them;
//   - up to Alarmed or Critical (or Alarmed to Critical) once the read has stayed up `riseMs`
//     (four reads in a row at 0.5 s); the level that counts is the lowest read while it held;
//   - down from Alarmed or Critical once it has stayed down `lowerMs`, and to -1 (no encounter
//     near read, or the code not as expected) only after `unknownMs`: an unknown read is not a calm.
struct AlarmTimes {
    uint64_t riseMs = 1500;
    uint64_t lowerMs = 5000;
    uint64_t unknownMs = 10000;
};

struct AlarmHold {
    bool seen = false;         // a first read was taken
    int held = -1;             // the alarm that counts
    int pending = -1;          // a change waiting to hold (meaningful while waitSinceMs != 0)
    uint64_t waitSinceMs = 0;  // 0: nothing waits
    int lastRead = -1;
};

struct AlarmStep {
    bool changed = false;      // `held` changed this read (from -> to)
    int from = -1, to = -1;
    bool waits = false;        // a change began to wait this read (the first read of it)
    bool dropped = false;      // a waiting change ended without holding (a flap)
    int flapLevel = -1;        // the level that did not hold (dropped)
    uint64_t flapMs = 0;       // how long it was read (dropped)
};

// One read of the alarm at `nowMs` (> 0). Changes `h`.
inline AlarmStep HoldAlarm(AlarmHold& h, int read, uint64_t nowMs, const AlarmTimes& t = AlarmTimes{}) {
    AlarmStep r;
    if (read < -1) read = -1;
    if (read > kCritical) read = kCritical;
    h.lastRead = read;
    auto commit = [&](int to) {
        r.changed = h.held != to;
        r.from = h.held;
        r.to = to;
        h.held = to;
        h.waitSinceMs = 0;
        h.pending = -1;
    };
    if (!h.seen) {
        h.seen = true;
        if (read < kAlarmed) {
            commit(read);  // the first read, under Alarmed: as it is
            return r;
        }
    }
    if (read == h.held) {
        if (h.waitSinceMs != 0) {
            r.dropped = true;
            r.flapLevel = h.pending;
            r.flapMs = nowMs - h.waitSinceMs;
            h.waitSinceMs = 0;
            h.pending = -1;
        }
        return r;
    }
    if (read < kAlarmed && h.held < kAlarmed) {
        if (h.waitSinceMs != 0) {  // a rise was waiting: it did not hold
            r.dropped = true;
            r.flapLevel = h.pending;
            r.flapMs = nowMs - h.waitSinceMs;
        }
        commit(read);
        return r;
    }
    const bool up = read > h.held;
    const bool wasUp = h.waitSinceMs != 0 && h.pending > h.held;
    if (h.waitSinceMs == 0 || up != wasUp) {
        if (h.waitSinceMs != 0) {  // it turned the other way: the earlier wait did not hold
            r.dropped = true;
            r.flapLevel = h.pending;
            r.flapMs = nowMs - h.waitSinceMs;
        }
        h.waitSinceMs = nowMs;
        h.pending = read;
        r.waits = true;
        return r;
    }
    // The same way as the wait: up counts the lowest level read while it held, down the highest.
    if (up ? read < h.pending : read > h.pending) h.pending = read;
    const uint64_t need = up ? t.riseMs : (h.pending < 0 ? t.unknownMs : t.lowerMs);
    if (nowMs - h.waitSinceMs >= need) commit(h.pending);
    return r;
}

// --- One attempt on a place -----------------------------------------------------------------------

struct Attempt {
    uint64_t id = 0;
    bool active = false;
    uint64_t beganMs = 0;
    bool clock = false;          // the relief clock runs
    uint64_t clockMs = 0;
    uint64_t nextWaveMs = 0;
    uint64_t firstWaveMs = 0;    // the first wave was sent (0: none yet)
    uint64_t arrivedMs = 0;      // the first relief member appeared in the world (0: none yet)
    int waves = 0;               // waves sent
    int sent = 0;                // relief asked in all (pulled + to make)
    int spotted = 0;             // SPOTTED this attempt
    int peakAlarm = -1;
    float peakHeat = 0.0f;
    bool died = false;           // the samurai died in it
    bool heldSaid = false;       // the "a wave waits" line, once per due wave
    bool spentSaid = false;
};

enum class Act : uint8_t { None, StartClock, Wave, Held, Spent };

inline const char* ActName(Act a) {
    switch (a) {
        case Act::None: return "none";
        case Act::StartClock: return "the clock starts";
        case Act::Wave: return "a wave";
        case Act::Held: return "a wave waits";
        case Act::Spent: return "no more relief";
    }
    return "?";
}

struct Obs {
    int alarm = -1;           // the place's alarm now (-1 not read)
    float heat = 0.0f;
    int fort = 0;             // the book's fort level of the place
    int partyWeight = 0;
    float swiftS = 0.0f;      // the Swift perk's seconds (WP2: 0 until read)
    uint64_t nowMs = 0;
};

struct Decision {
    Act act = Act::None;
    int size = 0;             // a wave: its size
    int wave = 0;             // a wave: its number (1..)
    float delayS = 0.0f;      // the clock's start: the first relief in this many s
    const char* why = "";
};

// One step of the director for the attempt `a` (four times a second). Changes `a`.
inline Decision Tick(Attempt& a, const Obs& o, const Settings& s) {
    Decision d;
    if (!a.active) return d;
    if (o.alarm > a.peakAlarm) a.peakAlarm = o.alarm;
    if (o.heat > a.peakHeat) a.peakHeat = o.heat;
    if (!a.clock) {
        const bool alarmed = o.alarm >= kAlarmed;
        if (!alarmed && !(o.heat >= s.startHeat)) return d;  // no alarm, no relief
        a.clock = true;
        a.clockMs = o.nowMs;
        d.act = Act::StartClock;
        d.delayS = FirstDelayS(o.heat, o.swiftS, s);
        a.nextWaveMs = o.nowMs + static_cast<uint64_t>(d.delayS * 1000.0f);
        d.why = alarmed ? (o.alarm >= kCritical ? "the alarm is critical" : "the alarm is up")
                        : "the heat passed start_heat";
        return d;
    }
    if (a.waves >= MaxWaves(o.fort) || a.sent >= s.most) {
        if (!a.spentSaid) {
            a.spentSaid = true;
            d.act = Act::Spent;
            d.why = a.sent >= s.most ? "the attempt's most is reached" : "every wave of its fort level is sent";
        }
        return d;
    }
    if (o.nowMs < a.nextWaveMs) return d;
    // Due. No alarm, no relief: it waits (the samurai slipped away and the place calmed down); after
    // the first, waves keep coming only while the heat stays up.
    const bool alarmDown = o.alarm < kAlarmed;
    const bool cold = a.waves > 0 && o.heat < s.gapHeat;
    if (alarmDown || cold) {
        if (!a.heldSaid) {
            a.heldSaid = true;
            d.act = Act::Held;
            d.why = alarmDown ? "the alarm is down (no alarm, no relief)" : "the heat is under gap_heat";
        }
        return d;
    }
    const int size = WaveSize(o.fort, o.partyWeight, o.heat, s, a.sent);
    if (size <= 0) {
        if (!a.spentSaid) {
            a.spentSaid = true;
            d.act = Act::Spent;
            d.why = "the attempt's most is reached";
        }
        return d;
    }
    a.heldSaid = false;
    a.waves++;
    a.sent += size;
    if (!a.firstWaveMs) a.firstWaveMs = o.nowMs ? o.nowMs : 1;
    a.nextWaveMs = o.nowMs + static_cast<uint64_t>(s.gapS * 1000.0f);
    d.act = Act::Wave;
    d.size = size;
    d.wave = a.waves;
    d.why = a.waves == 1 ? "the clock ran out" : "the heat is still up";
    return d;
}

// --- Where a wave comes from ----------------------------------------------------------------------

inline constexpr int kMostHeld = 8;

struct Plan {
    int pulled = 0;            // a) the game's own people of the held places pulled
    int places = 0;            // a) how many held places (the first `places` of the list)
    bool pull[kMostHeld] = {}; // a) which of the list are pulled
    int add = 0;               // b) members to add to the place's own rosters
    int fromFar = 0;           // c) members to add far out
};

// `heldAlive`: the hostile people standing in each held place not pulled yet, nearest first
// (`heldCount` of them, at most kMostHeld read). `ownRosters`: the contested place has a live
// roster of its own to add to (b); `farDonor`: a roster in the far band (c). A held place is pulled
// whole (its encounter is alarmed), so only one that fits in what is left of the wave; places with
// nobody standing are skipped.
inline Plan Split(int size, const int* heldAlive, int heldCount, bool ownRosters, bool farDonor, const Settings& s) {
    Plan p;
    int left = size > 0 ? size : 0;
    if (s.pull && heldAlive) {
        const int n = heldCount < kMostHeld ? heldCount : kMostHeld;
        for (int i = 0; i < n && left > 0; ++i) {
            const int alive = heldAlive[i];
            if (alive <= 0 || alive > left) continue;
            p.pull[i] = true;
            p.pulled += alive;
            p.places++;
            left -= alive;
        }
    }
    if (left > 0 && s.bodies && s.add && ownRosters) {
        p.add = left;
        left = 0;
    }
    if (left > 0 && s.bodies && s.farOn && farDonor) {
        p.fromFar = left;
        left = 0;
    }
    return p;
}

// Whether a far donor stands on the side away from the samurai's approach: `dx`,`dy` the donor
// from the place, `ax`,`ay` the samurai from the place when the clock started (any length).
inline bool AwaySide(float dx, float dy, float ax, float ay) {
    const float al = std::sqrt(ax * ax + ay * ay);
    if (!(al > 1.0f)) return true;  // the approach is not known: any side
    return dx * ax + dy * ay <= 0.0f;
}

// --- The relief's arrival -------------------------------------------------------------------------

// `appeared` relief members of this attempt appeared in the world since the last call (the spawn
// system's Appeared notes). The first one is the relief's arrival: true once, when it is noted, so
// the game side tells the territory (Swift lost) and logs it. Nothing appears before a wave is sent;
// an Appeared before that is not this attempt's and is ignored. If none ever appears (the place fell
// first, or every request was refused), relief never arrived and Swift stands.
inline bool NoteAppeared(Attempt& a, int appeared, uint64_t nowMs) {
    if (!a.active || a.arrivedMs || appeared <= 0 || !a.firstWaveMs) return false;
    a.arrivedMs = nowMs ? nowMs : 1;
    return true;
}

// The rosters of the held places pulled this attempt (a: no body is made, so no Appeared note ever
// comes for them). They arrive when one of their people stands within `camp` m of the contested
// place. A roster with somebody there already when it is pulled is left out: who of it stands there
// later says nothing.
struct PulledRosters {
    static constexpr int kMost = 32;
    uintptr_t roster[kMost] = {};
    int count = 0;
    bool Has(uintptr_t r) const {
        for (int i = 0; i < count; ++i) {
            if (roster[i] == r) return true;
        }
        return false;
    }
    // True when it is followed from now on. `here`: the rosters with somebody at the place now.
    bool Add(uintptr_t r, const uintptr_t* here, int hereCount) {
        if (!r || Has(r) || count >= kMost) return false;
        for (int i = 0; i < hereCount; ++i) {
            if (here[i] == r) return false;
        }
        roster[count++] = r;
        return true;
    }
};

// How many of the rosters with somebody at the place now (`here`) are pulled ones.
inline int PulledHere(const PulledRosters& p, const uintptr_t* here, int hereCount) {
    int n = 0;
    for (int i = 0; i < hereCount; ++i) n += here[i] && p.Has(here[i]) ? 1 : 0;
    return n;
}

// --- The verdicts when the place falls --------------------------------------------------------------

struct Verdict {
    bool unseen = false;    // nobody SPOTTED the samurai in the attempt
    bool swift = false;     // it fell after the alarm, before the first relief arrived
    bool unbroken = false;  // no death in the attempt
};

inline Verdict Judge(const Attempt& a, uint64_t fellMs, const Settings& /*s*/) {
    Verdict v;
    v.unseen = a.spotted == 0;
    // Swift: the alarm was raised and the place fell before any relief arrived (NoteAppeared).
    v.swift = a.clock && (a.arrivedMs == 0 || fellMs < a.arrivedMs);
    v.unbroken = !a.died;
    return v;
}

// "Unseen, Swift" (the earned ones, comma-joined) into `out`; "" for none.
inline const char* VerdictText(const Verdict& v, char* out, int size) {
    if (!out || size <= 0) return "";
    out[0] = 0;
    int used = 0;
    const auto put = [&](const char* s) {
        if (used > 0) {
            for (const char* c = ", "; *c && used < size - 1; ++c) out[used++] = *c;
        }
        for (int i = 0; s[i] && used < size - 1; ++i) out[used++] = s[i];
        out[used] = 0;
    };
    if (v.unseen) put("Unseen");
    if (v.swift) put("Swift");
    if (v.unbroken) put("Unbroken");
    return out;
}

}  // namespace tsv::reinforce
