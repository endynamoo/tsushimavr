#pragma once

// The first-run controls card (2026-12-14, PSVR2-TESTER-ISSUES-2026-12-12.md item 4: "I have no
// idea how to do anything", 13:55; the clap and the guide found by accident at 32:31). A short
// card in the headset, on the in-game VR menu's Settings page (its own page would be an eighth:
// InGameMenu.h kMaxPages): where the menu is, Training (the yard), the controls guide, recenter,
// crouch and the D-pad. EXPERIMENTAL, as the PSVR2 work it came with (docs/PSVR2.md).
//
// Once: on a game start whose tsushimavr_state.txt has no controls_card_seen=1, after kWaitS of
// continuous play (Jin's eyes, no cutscene, standoff or skip ring) with the hands free, the
// in-game menu opens on it, and controls_card_seen=1 is saved at once. Settings has a "Tips"
// row that shows it again. no_controls_card.txt stops the first opening (the row stays). Its
// rows are one word each (InGameMenu.h OneWord): Tips on Settings, Done on the card.
//
// Pure: the lines and the timer. xr/HeadTracking.cpp shows it (tests/psvr2_selftest.cpp).

#include <cstdint>
#include <string>
#include <vector>

namespace tsv::controlscard {

inline constexpr const char* kSeenKey = "controls_card_seen";
inline constexpr const wchar_t* kSwitchFile = L"no_controls_card.txt";
inline constexpr float kWaitS = 20.0f;
inline constexpr const char* kTitle = "First steps";
inline constexpr const char* kRowShow = "Tips";  // Settings' row: the card again
inline constexpr const char* kRowDone = "Done";  // the card's row: back to Settings
// The panel's lines: 10 at most (InGameMenu.h kMaxLines), about 73 letters across.
inline constexpr size_t kMaxLetters = 72;

// The card's lines. `sense`: the controllers are taken to be PSVR2 Sense controllers.
inline std::vector<std::string> Lines(bool sense) {
    std::vector<std::string> lines = {
        "Menu: the left menu button, or a quick clap of both grips and triggers.",
        "New to fighting? Menu > Training: dummies and a lesson per move.",
        "Every control: Menu > Settings > Controls.",
        "Recenter: hold the right stick in for a second (it buzzes).",
        "Crouch: crouch for real, or tap the right stick in.",
        "D-pad: hold the right stick in, then push the left stick that way.",
        "Sword: grip the hilt at your left hip and pull. Open the hand to drop.",
        "Dropped it? Point that hand at it and grip: it flies back.",
    };
    if (sense) {
        lines.push_back("PSVR2: no thumb rest, so rest your thumb on the stick instead.");
    } else {
        lines.push_back("Horse: hand at your mouth, thumb on its rest (or on the stick).");
    }
    lines.push_back("Settings > Tips shows this again.");
    return lines;
}

// controls_card_seen=1 on a line of `text`.
inline bool SeenFromText(const std::string& text) {
    const std::string seen = std::string(kSeenKey) + "=1";
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == seen) return true;
        at = end + 1;
    }
    return false;
}

// Once: true when the card should open. `seen`: controls_card_seen=1 (or the switch stops it).
// `gameplay`: play now; `free`: nothing in the hands, no menu up. `dt` in s.
class FirstCard {
public:
    bool Update(bool seen, bool gameplay, bool free, float dt) {
        if (seen || done_) return false;
        if (!(dt > 0.0f)) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f;  // a hitch is not play
        if (!gameplay) {
            played_ = 0.0f;
            return false;
        }
        played_ += dt;
        if (played_ < kWaitS || !free) return false;
        done_ = true;
        return true;
    }
    bool done() const { return done_; }
    float played() const { return played_; }

private:
    float played_ = 0.0f;
    bool done_ = false;
};

}  // namespace tsv::controlscard
