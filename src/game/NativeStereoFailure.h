#pragma once

// native_stereo_failed.txt: native stereo (native_stereo.txt `on`) could not run, and the
// player was told (game/SyncStereo.h, no silent fall-back). Written by the mod at the failure;
// the launcher shows it once when it next opens (and marks it seen=1); the mod removes it once
// `on` held at a later start. No game or Windows code: the mod, the launcher and their
// selftests read it the same way.

#include <string>

namespace tsv::syncstereo {

// native_stereo_failed.txt: written by the mod at a failure, read (and marked seen) by the
// launcher; removed by the mod once `on` held (kGuardClearRuns).
inline constexpr const wchar_t* kFailedFile = L"native_stereo_failed.txt";

struct Failure {
    bool there = false;
    std::string when;    // local time
    std::string reason;
    bool fallback = false;  // the run went on in AER (`on fallback`); else the game closed
    bool seen = false;      // the launcher showed it
};

inline std::string FailureText(const Failure& f) {
    std::string reason = f.reason;
    for (char& c : reason) {
        if (c == '\r' || c == '\n') c = ' ';
    }
    std::string text = "# native stereo failed (game/SyncStereo.h); the launcher shows it once\n";
    text += "when=" + f.when + "\nreason=" + reason + "\naction=" + (f.fallback ? "fallback" : "quit") + "\n";
    if (f.seen) text += "seen=1\n";
    return text;
}

inline Failure ParseFailure(bool there, const std::string& text) {
    Failure f;
    f.there = there;
    if (!there) return f;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.rfind("when=", 0) == 0) f.when = line.substr(5);
        else if (line.rfind("reason=", 0) == 0) f.reason = line.substr(7);
        else if (line.rfind("action=", 0) == 0) f.fallback = line.substr(7) == "fallback";
        else if (line.rfind("seen=", 0) == 0) f.seen = line.substr(5) == "1";
    }
    return f;
}

}  // namespace tsv::syncstereo
