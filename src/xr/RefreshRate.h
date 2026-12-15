#pragma once

// headset-rate (fix/vr-fg-refresh, 2026-12-15): the headset's refresh rate asked of the runtime
// through XR_FB_display_refresh_rate (xrEnumerateDisplayRefreshRatesFB, xrGetDisplayRefreshRateFB,
// xrRequestDisplayRefreshRateFB; Khronos OpenXR 1.0 spec, "XR_FB_display_refresh_rate"), and the
// 10 s check of whether the XR loop really runs at the rate the runtime's frame period names.
//
// Why (the 12-14 logs, Quest 3 over Virtual Desktop): xrWaitFrame's predictedDisplayPeriod said
// 90 Hz, yet the loop ran 72.0 loops a second in every run, in menus at 90 game presents a second
// and in native stereo pairs alike: xrWaitFrame returned at once (0.0 ms) and xrEndFrame blocked
// 11.6 ms, and when the loop's own GPU wait grew the end's block shrank by as much, the sum held
// at 13.9 ms. That is the runtime pacing at 72 Hz in xrEndFrame while its frame period says 90:
// a refresh lock below the mod, so the game's frame generation per eye could not raise the
// picture past 72 (its made frames do reach the loop: 20 made pairs a second were shown).
// The mod never asked the runtime for a rate (the extension was on for its event only).
//
// The mod asks once a session, never for a LOWER rate than the runtime's own (the owner's rule:
// never lower the headset's frame rate), and logs what the runtime says; the 10 s line names the
// cause in one run. No Windows or OpenXR code here: tests/refresh_rate_selftest.cpp checks it.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace tsv::refreshrate {

inline constexpr const wchar_t* kSwitchFile = L"headset_rate.txt";

// --- The switch ---------------------------------------------------------------------------------

enum class Ask {
    Period,  // the default: the rate the runtime's frame period names (the player's choice in the
             // streamer), when the runtime's refresh rate is below it
    Max,     // the highest rate the runtime lists
    Hz,      // a rate given as a number: the listed rate nearest it
    Keep,    // ask nothing (the 10 s check still runs)
};

struct Settings {
    bool there = false;
    Ask ask = Ask::Period;
    double hz = 0.0;  // Ask::Hz
};

inline Settings Parse(bool there, const std::string& text) {
    Settings s;
    s.there = there;
    std::string w;
    const auto take = [&]() {
        if (w.empty()) return;
        if (w == "max" || w == "highest") {
            s.ask = Ask::Max;
        } else if (w == "keep" || w == "none") {
            s.ask = Ask::Keep;
        } else if (w == "period" || w == "match") {
            s.ask = Ask::Period;
        } else {
            const double n = std::atof(w.c_str());
            if (n >= 20.0 && n <= 500.0) {
                s.ask = Ask::Hz;
                s.hz = n;
            }
        }
        w.clear();
    };
    for (char c : text) {
        if (c == '#') break;  // the rest is a comment
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '=' || c == ',') {
            take();
        } else {
            w += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }
    }
    take();
    return s;
}

inline const char* AskText(Ask a) {
    switch (a) {
        case Ask::Period: return "the rate the runtime's frame period names";
        case Ask::Max: return "the highest listed rate";
        case Ask::Hz: return "the listed rate nearest the number";
        case Ask::Keep: return "nothing (keep)";
    }
    return "";
}

// --- The rate to ask for ------------------------------------------------------------------------

// The rate to request (0: none). `listed` the runtime's rates, `current` its refresh rate now
// (xrGetDisplayRefreshRateFB, 0 unknown), `periodHz` the rate xrWaitFrame's period names (0
// unknown). Never a rate below `current` or below `periodHz`: asking can only raise it. A rate
// that is not listed is never asked (the runtime would refuse it). Equal to the current rate
// while the period names a higher one: asked anyway (the runtime is told again what it says).
inline double Pick(const Settings& s, const float* listed, uint32_t count, double current, double periodHz) {
    if (s.ask == Ask::Keep || !listed || count == 0) return 0.0;
    const double floor = current > periodHz ? current : periodHz;
    double best = 0.0;
    const auto listedNear = [&](double want) {
        double near = 0.0;
        for (uint32_t i = 0; i < count; ++i) {
            const double r = listed[i];
            if (r <= 0.0) continue;
            if (near <= 0.0 || std::fabs(r - want) < std::fabs(near - want)) near = r;
        }
        return near;
    };
    switch (s.ask) {
        case Ask::Max:
            for (uint32_t i = 0; i < count; ++i) {
                if (listed[i] > best) best = listed[i];
            }
            break;
        case Ask::Hz:
            best = listedNear(s.hz);
            break;
        case Ask::Period:
            if (periodHz <= 0.0) return 0.0;
            best = listedNear(periodHz);
            if (std::fabs(best - periodHz) > 1.0) return 0.0;  // the period's rate is not listed
            break;
        case Ask::Keep:
            return 0.0;
    }
    if (best <= 0.0) return 0.0;
    if (floor > 0.0 && best < floor - 0.5) return 0.0;  // never lower
    // Already there, and the runtime agrees with its period: nothing to ask.
    if (current > 0.0 && std::fabs(best - current) <= 0.5 &&
        (periodHz <= 0.0 || std::fabs(periodHz - current) <= 0.5)) {
        return 0.0;
    }
    return best;
}

// --- The 10 s check -----------------------------------------------------------------------------

struct Window {
    double seconds = 0.0;
    uint32_t loops = 0;
    double waitMs = 0.0;   // xrWaitFrame, summed
    double endMs = 0.0;    // xrEndFrame, summed
    double periodHz = 0.0; // the rate the runtime's frame period names
    double fbHz = 0.0;     // xrGetDisplayRefreshRateFB now (0: not known)
};

enum class Verdict {
    None,         // too short a window, or no rate known
    Keeps,        // the loop runs at the period's rate
    RuntimeLower, // the runtime's own refresh rate (FB) is below its period's rate, the loop at it
    EndPaced,     // the runtime holds the loop in xrEndFrame below its period's rate: a lock in
                  // the runtime or streamer (Virtual Desktop's frame rate), not the mod's work
    OwnWork,      // xrWaitFrame does not hold the loop and xrEndFrame is short: the loop's own work
};

inline double LoopsPerS(const Window& w) { return w.seconds > 0.0 ? w.loops / w.seconds : 0.0; }

inline Verdict Judge(const Window& w) {
    if (w.seconds < 1.0 || w.loops < 10 || w.periodHz <= 0.0) return Verdict::None;
    const double rate = LoopsPerS(w);
    if (rate >= w.periodHz * 0.95) return Verdict::Keeps;
    if (w.fbHz > 0.0 && w.fbHz < w.periodHz - 0.5 && std::fabs(rate - w.fbHz) <= w.fbHz * 0.05) {
        return Verdict::RuntimeLower;
    }
    const double loopMs = 1000.0 / rate;
    const double end = w.endMs / w.loops;
    const double wait = w.waitMs / w.loops;
    if (end > wait && end >= loopMs * 0.4) return Verdict::EndPaced;
    return Verdict::OwnWork;
}

inline const char* VerdictText(Verdict v) {
    switch (v) {
        case Verdict::None: return "not judged (too short, or no rate yet)";
        case Verdict::Keeps: return "the loop keeps the headset's rate";
        case Verdict::RuntimeLower:
            return "REFRESH LOCK: the runtime's own refresh rate is below the rate its frame period names, and the "
                   "loop runs at it (the request above, or the streamer's frame rate setting, raises it)";
        case Verdict::EndPaced:
            return "REFRESH LOCK: the runtime holds each loop in xrEndFrame below the rate its frame period names "
                   "(xrWaitFrame does not wait): the runtime or the streamer paces at the lower rate, not the "
                   "mod's work (Virtual Desktop: its frame rate in the headset's settings)";
        case Verdict::OwnWork:
            return "the loop's own work is longer than a headset frame (xrWaitFrame and xrEndFrame both short)";
    }
    return "";
}

inline void Format(const Window& w, char* out, size_t size) {
    const double loops = w.loops ? static_cast<double>(w.loops) : 1.0;
    char fb[48];
    if (w.fbHz > 0.0) {
        std::snprintf(fb, sizeof(fb), "%.1f Hz", w.fbHz);
    } else {
        std::snprintf(fb, sizeof(fb), "not known");
    }
    std::snprintf(out, size,
                  "xr refresh: 10 s: the loop ran %.1f/s; the frame period names %.1f Hz, the runtime's refresh rate "
                  "%s; xrWaitFrame %.2f ms, xrEndFrame %.2f ms, the rest %.2f ms a loop: %s",
                  LoopsPerS(w), w.periodHz, fb, w.waitMs / loops, w.endMs / loops,
                  w.loops && w.seconds > 0.0 ? w.seconds * 1000.0 / loops - (w.waitMs + w.endMs) / loops : 0.0,
                  VerdictText(Judge(w)));
}

}  // namespace tsv::refreshrate
