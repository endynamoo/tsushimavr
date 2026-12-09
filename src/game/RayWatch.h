#pragma once

// Why the mod's world rays found nothing (bout 234, 2026-12-08): for twelve minutes every
// dropped katana and tanto landed "at foot height (no rays)", stuck in "not known", fell
// through rocks, and the hands went into rocks (no "touch:" line at all, against 7 to 9 in
// each of the sessions before that day). The only clue in the log was "ground: not cast on
// thread 18820: the game has not cast a ray on it", 2,500 times. The mod casts only on a
// thread where the game has cast a ray itself (GroundRay.h: the camera's thread for the hands,
// the blade and the dropped items; the start of the game's ray function on any other thread
// for the deferred rays and, since bout 163, the dropped items too). The deferred route gave
// no answer either, so the log could not tell whether the game stopped casting through its
// ray function, the hooks stopped running, or the threads that cast never asked.
//
// These counts say which, once every few seconds (GroundRay.cpp Heartbeat). No game or
// Windows code here, so the verdict is tested on its own (ray_watch_selftest).

#include <cstdint>
#include <cstdio>

namespace tsv::raywatch {

struct Counts {
    uint64_t gameRays = 0;       // the game's own rays (the hook inside its ray function)
    unsigned gameThreads = 0;    // threads it has cast on so far
    uint64_t startOnGame = 0;    // the start hook on such a thread (where deferred rays go)
    uint64_t cameraAnswers = 0;  // dropped items' questions answered on the camera's thread
    uint64_t hookAnswers = 0;    // and at the start hook, on the game's threads
    uint64_t refused = 0;        // questions the camera's thread could not cast
    bool cameraCasts = false;    // the camera's thread may cast (MayCast)
    bool cameraOwn = false;      // by its own scratch memory: the game has not cast there yet
    unsigned cameraThread = 0;
};

// Whether a thread may call the game's ray function (bout 239, 2026-12-08). The function keeps
// its temporary memory in a per-thread scratch stack ([TLS + 0x18], made on demand by
// +0x4BE630) once the thread's TLS is set up (the byte [TLS + 0x160]). The mod used to wait for
// the game to cast a ray on the thread first, as proof. But Jin's own ground check casts through
// other functions (+0x596E80, +0x593E50), and the callers of +0x5950E0 are the AI's and the
// spawns': where nobody else is about, the game cast none for minutes (0 rays in 176 s, then
// the first 50 ms after a systemic spawn), and every ray of the mod's was refused. So the
// camera's thread (the game's own, where the game does cast later) may also cast once its
// scratch stack and TLS are there; any other thread still waits for a game ray.
struct Scratch {
    bool known = false;      // the TLS slot could be read (the code's bytes were as expected)
    bool tlsReady = false;   // [TLS + 0x160] set
    uintptr_t stack = 0;     // [TLS + 0x18]
};

enum class Route : uint8_t { None, GameCast, OwnScratch };

inline Route MayCast(bool gameCast, bool cameraThread, const Scratch& s) {
    if (gameCast) {
        return Route::GameCast;
    }
    if (cameraThread && s.known && s.tlsReady && s.stack >= 0x10000) {
        return Route::OwnScratch;
    }
    return Route::None;
}

enum class Verdict {
    Fine,           // the camera's thread casts: the hands, the blade and the drops have rays
    NoGameRays,     // the game cast nothing through its ray function: nothing can be cast
    NoStartHook,    // the game cast, but the start hook never ran on those threads
    HookAnswers,    // the camera's thread cannot cast, the drops are answered on game threads
    HookSilent,     // the hook ran on casting threads but answered no drop that waited
    CameraNoRays,   // the camera's thread cannot cast and no drop waited: the hands have none
};

// `now` against the counts of the last line.
inline Verdict Judge(const Counts& now, const Counts& before) {
    const uint64_t rays = now.gameRays - before.gameRays;
    const uint64_t start = now.startOnGame - before.startOnGame;
    const uint64_t refused = now.refused - before.refused;
    const uint64_t hook = now.hookAnswers - before.hookAnswers;
    if (now.cameraCasts) {
        return Verdict::Fine;
    }
    if (rays == 0) {
        return Verdict::NoGameRays;
    }
    if (start == 0) {
        return Verdict::NoStartHook;
    }
    if (refused > 0) {
        return hook > 0 ? Verdict::HookAnswers : Verdict::HookSilent;
    }
    return Verdict::CameraNoRays;
}

inline const char* VerdictText(Verdict v) {
    switch (v) {
        case Verdict::Fine:
            return "the camera's thread casts: the hands, the blade and the dropped things have rays";
        case Verdict::NoGameRays:
            return "the game cast NO ray through its ray function (+0x5950E0): nothing of the "
                   "mod's can be cast (dropped things land at his feet' height, the hands and the "
                   "blade go through everything)";
        case Verdict::NoStartHook:
            return "the game cast, but the start hook (+0x5950E0) never ran on those threads: "
                   "the deferred rays and the dropped things get no answer";
        case Verdict::HookAnswers:
            return "the camera's thread cannot cast: the dropped things are answered on the "
                   "game's threads, but the hands and the drawn blade go through everything";
        case Verdict::HookSilent:
            return "the camera's thread cannot cast, and the start hook ran on the game's "
                   "threads but answered no dropped thing that waited";
        case Verdict::CameraNoRays:
            return "the camera's thread cannot cast: the hands and the drawn blade go through "
                   "everything";
    }
    return "?";
}

// The log line's text (after "ground: "), into `out`.
inline void Text(const Counts& now, const Counts& before, double seconds, char* out,
                 size_t size) {
    std::snprintf(out, size,
                  "%s; in %.0f s: the game's rays %llu (on %u threads so far), the start hook on "
                  "them %llu, dropped things answered %llu on the camera's thread (%u, %s) and "
                  "%llu on the game's, %llu not cast",
                  VerdictText(Judge(now, before)), seconds,
                  static_cast<unsigned long long>(now.gameRays - before.gameRays),
                  now.gameThreads,
                  static_cast<unsigned long long>(now.startOnGame - before.startOnGame),
                  static_cast<unsigned long long>(now.cameraAnswers - before.cameraAnswers),
                  now.cameraThread,
                  !now.cameraCasts ? "has NOT cast"
                  : now.cameraOwn  ? "casts on its own scratch: the game has not cast there"
                                   : "casts",
                  static_cast<unsigned long long>(now.hookAnswers - before.hookAnswers),
                  static_cast<unsigned long long>(now.refused - before.refused));
}

// How often a line is written (ms): often while something is wrong, else once a minute.
inline uint64_t Interval(Verdict v) { return v == Verdict::Fine ? 60000 : 10000; }

}  // namespace tsv::raywatch
