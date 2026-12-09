#pragma once

// The cutscene fast-forward in flat mode (flat_ff.txt). The owner (2026-12-09): the flat probe
// runs (flat_mode.txt) sit through ~30 minutes of prologue cutscenes; "Make sure the cutscene
// fast-forward works in flat mode; we'll make it a real skip later."
//
// With flat_mode.txt the mod stays off. flat_ff.txt adds only what the VR fast-forward
// (game/CutsceneSkip.h, docs/CUTSCENE-SKIP.md) needs: View::SetPose hooked to tell a cutscene
// from play, and the game's clock slot set on the game's thread. Two modes:
//
//   auto (the default): every cutscene is fast-forwarded once it has run `arm` seconds;
//                       B on the pad or Escape stops it for that cutscene.
//   hold:               hold A on the pad, or Enter or Space, `hold` seconds to fast-forward;
//                       B or Escape stops it.
//
// (In auto mode the hold also starts one, for a cutscene that was stopped.) Pure logic, tested
// offline by flat_ff_selftest; the game side is game/FlatFastForwardGame.cpp.

#include <cstdint>
#include <string>

#include "game/CutsceneSkip.h"

namespace tsv::flatff {

// --- flat_ff.txt ---------------------------------------------------------------------------------

enum class Mode : uint8_t { Off, Auto, Hold };

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Off: return "off";
        case Mode::Auto: return "auto";
        case Mode::Hold: return "hold";
    }
    return "?";
}

struct Settings {
    Mode mode = Mode::Auto;
    float armSeconds = 1.0f;  // auto: a cutscene this long before it is fast-forwarded
    // The fast-forward's own numbers (speed, max, mute, hold, chain), as in cutscene_skip.txt;
    // its on/off is flat_ff.txt's mode.
    cutsceneskip::Settings skip;
};

// The file: "auto" | "hold" | "off", "arm <s>" (0 to 10), and any line of cutscene_skip.txt but
// its on/off ("speed 32", "mute 0", "hold 1.5", "max 300", "chain 3"). # comments. Empty: auto.
inline Settings Parse(const std::string& text, int* bad = nullptr) {
    Settings settings;
    int wrong = 0;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        size_t i = 0;
        const auto word = [&]() {
            while (i < line.size() && cutsceneskip::detail::Space(line[i])) ++i;
            const size_t start = i;
            while (i < line.size() && !cutsceneskip::detail::Space(line[i])) ++i;
            return line.substr(start, i - start);
        };
        const std::string name = word();
        if (name.empty() || name[0] == '#') continue;
        if (cutsceneskip::detail::Same(name, "auto") || cutsceneskip::detail::Same(name, "on")) {
            settings.mode = Mode::Auto;
        } else if (cutsceneskip::detail::Same(name, "hold") && word().empty()) {
            settings.mode = Mode::Hold;  // "hold" alone: the mode; "hold <s>": the hold's time
        } else if (cutsceneskip::detail::Same(name, "off")) {
            settings.mode = Mode::Off;
        } else if (cutsceneskip::detail::Same(name, "arm")) {
            float value = 0.0f;
            if (cutsceneskip::detail::Number(word(), &value) && word().empty() && value >= 0.0f &&
                value <= 10.0f) {
                settings.armSeconds = value;
            } else {
                ++wrong;
            }
        } else if (!cutsceneskip::ParseLine(line, &settings.skip)) {
            ++wrong;
        }
    }
    settings.skip.on = settings.mode != Mode::Off;
    if (settings.skip.tapSeconds >= settings.skip.holdSeconds) {
        settings.skip.tapSeconds = 0.5f * settings.skip.holdSeconds;
    }
    if (bad) *bad = wrong;
    return settings;
}

// --- The main view's camera (as CameraProbe.cpp KindOf has it, without first_person_cameras) ---

// View::SetPose's callers (return addresses, offsets in the exe, build v1053.9.1110.1020).
inline constexpr uint32_t kGameplayReturn = 0x6740C1;  // the gameplay camera
inline constexpr uint32_t kWarpReturn = 0x9170CC;      // a warp: says nothing of the owner
inline constexpr uint32_t kMenuReturn = 0xA38D31;      // the menu camera (title, pause)

enum class Kind : uint8_t { Other, Gameplay, Scripted, Menu };

// Another view, or a warp: Other. Any owner but the gameplay's and the menu's: Scripted (a
// cutscene, or a scripted shot in play such as a finisher's).
inline Kind Classify(uintptr_t view, uintptr_t mainView, uint32_t site) {
    if (!mainView || view != mainView || site == kWarpReturn) return Kind::Other;
    if (site == kGameplayReturn) return Kind::Gameplay;
    if (site == kMenuReturn) return Kind::Menu;
    return Kind::Scripted;
}

// --- Auto ------------------------------------------------------------------------------------

// Whether to start a fast-forward now, by itself. Once an input frame, after the run's update
// of the frame before (`active`, `ended`). A cutscene the player stopped (B, Escape: `cancel`, also
// before it began), or that ran too long, is not started again until the gameplay camera is back.
class Auto {
public:
    bool Update(const cutsceneskip::Seen& seen, uint64_t now, bool active,
                cutsceneskip::End ended, bool cancel, const Settings& settings) {
        using cutsceneskip::End;
        const bool cutscene = cutsceneskip::CutsceneNow(seen, now);
        if (ended == End::Cancelled || ended == End::TooLong || ended == End::Off ||
            (cancel && cutscene)) {
            declined_ = true;
            declinedAt_ = now;
        }
        if (declined_ && seen.gameplay > declinedAt_) declined_ = false;
        if (!cutscene) {
            since_ = 0;
            return false;
        }
        if (since_ == 0) since_ = now;
        if (settings.mode != Mode::Auto || active || declined_) return false;
        return now - since_ >= static_cast<uint64_t>(settings.armSeconds * 1000.0f);
    }

    bool declined() const { return declined_; }

private:
    uint64_t since_ = 0;  // the cutscene seen since (0: none now)
    bool declined_ = false;
    uint64_t declinedAt_ = 0;
};

// --- The time saved --------------------------------------------------------------------------

// Real time and the game's time over one fast-forward: the game's scale each frame times the
// frame's real time. Saved: the game's time less the real time.
struct Saving {
    double real = 0.0;
    double game = 0.0;

    void Add(float dt, float scale) {
        if (!(dt > 0.0f) || dt > 0.5f) return;  // a hitch: not counted
        if (!(scale >= 0.0f) || scale > 1000.0f) scale = 1.0f;  // not readable: real time
        real += dt;
        game += static_cast<double>(dt) * scale;
    }
    double saved() const { return game > real ? game - real : 0.0; }
};

}  // namespace tsv::flatff
