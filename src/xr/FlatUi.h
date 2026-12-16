#pragma once

// The game's flat-screen UI in the headset when the game waits for the player (flat_ui.txt;
// docs/FLOATING-UI.md, "The flat UI when the game waits"). The owner (2026-12-11): "We need
// that flat screen UI showing up in the XR view ... figure out how to get the flat screen to
// show up on the XR view."
//
// In play the eyes get the world without the game's UI (render/HudSplitRules.h CleanWorld) and
// the HUD's parts on quads (xr/HudLayout.h). A modal card, a time stop for a tutorial's
// prompt, a confirm box or a choice was on the flat window but not in the headset (the release
// notes' known issue: "Item pop-ups ... show on the flat screen but not in the headset"), so
// the player could not see what the game waited for. While the game waits, the headset now
// shows the game's whole flat image, the UI pass composited as the window shows it, on the
// floating screen in front of the player (xr/FloatingUi.h), and goes back to Jin's eyes when it
// is dismissed.
//
// What counts as the game waiting (Inputs), each logged by name when it starts the screen:
//   - a modal screen of the game's (kModalScreens: a choice, the haiku, the mission start, the
//     survey, the mission failed screen, the confirm box, the full-screen reward / tool / upsell
//     / invite cards) up: its menu active (a CMenu), or shown and active (any other screen);
//   - a game menu screen already sent to the floating screen (menu_button.txt `screen`,
//     ingamemenu::GameMenuScreen), named for the log; alone, it has no hold (its watch waited);
//   - the game's time stopped in play (xr/FreezePrompt.h: a tutorial's prompt waits);
//   - a script's prompt stop standing in play (game/PromptStop.h: a new item's card);
//   - a card on the HUD (xr/HudLayout.h, the card detection): in `auto` only while the screen
//     is already up for one of the above, which keeps it up until the card goes (at most
//     kCardKeepMs); in `always` a card alone shows it too (not with game_hud.txt off: the player
//     asked for no game HUD, and a card alone does not wait).
// A trigger must stand kSettleMs (a card the mod stamps out in 100-150 ms never shows it), and
// the screen stays kHoldMs after the last one (no flicker between a card and the next).
//
// flat_ui.txt: `auto` (no file, or an empty file), `always` (a HUD card alone too) or `never`
// (the headset as before: the game's menus keep their own screen, menu_button.txt). `#` starts
// a comment; an unknown word is logged and leaves the mode as read so far.
//
// Never while the mod's own VR menu has the hands (its pause is no prompt). Out of play (a
// menu, the map, a cutscene, a load) the floating screen is up anyway: nothing to decide.
//
// Pure (no Windows, no game, no D3D12): tests/flat_ui_selftest.cpp.

#include <cstdint>
#include <string>

#include "game/GameMenu.h"
#include "xr/GameHud.h"

namespace tsv::flatui {

enum class Mode { Auto = 0, Always = 1, Never = 2 };

struct Config {
    Mode mode = Mode::Auto;
    bool unknown = false;  // a word not understood (logged)
};

inline const char* Name(Mode m) {
    return m == Mode::Always ? "always" : (m == Mode::Never ? "never" : "auto");
}

inline Config Parse(const std::string& text) {
    Config c;
    std::string word;
    bool comment = false;
    const auto take = [&]() {
        if (word.empty()) return;
        for (char& ch : word) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        if (word == "auto" || word == "on" || word == "1") {
            c.mode = Mode::Auto;
        } else if (word == "always") {
            c.mode = Mode::Always;
        } else if (word == "never" || word == "off" || word == "0") {
            c.mode = Mode::Never;
        } else {
            c.unknown = true;
        }
        word.clear();
    };
    for (const char ch : text) {
        if (ch == '\n' || ch == '\r') {
            take();
            comment = false;
            continue;
        }
        if (comment) continue;
        if (ch == '#') {
            take();
            comment = true;
            continue;
        }
        if (ch == ' ' || ch == '\t' || ch == ',' || ch == ';') {
            take();
            continue;
        }
        word += ch;
    }
    take();
    return c;
}

// --- The game's modal screens (game/GameMenu.h ids) ------------------------------------------

// The screens that wait for the player's input in play and are not the game's menus proper
// (those are gamemenu::IsMenuScreen, sent to the floating screen by menu_button.txt `screen`):
// 73 HaikuMenu, 74 PlayerChoiceMenu, 75 StartMissionMenu, 76 SurveyLandscapeMenu,
// 77 MissionFail, 82 ConfirmationPopup, and the full-screen cards 83 RewardCelebration,
// 85 ToolUnlockFullscreen, 86 UpsellNotification, 87 LegendsInvite.
inline constexpr int kModalScreens[] = {73, 74, 75, 76, 77, 82, 83, 85, 86, 87};

inline bool IsModalScreen(int id) {
    for (const int m : kModalScreens) {
        if (m == id) return true;
    }
    return false;
}

// Whether a modal screen is up: its menu active (a CMenu: the cards are "hidden, menu ACTIVE"
// while they wait, bout 266), or shown and active (a screen that is not a CMenu).
inline bool ModalScreenUp(int id, const gamemenu::Screen& s) {
    if (!IsModalScreen(id) || !s.present) return false;
    if (s.menu) return s.menuActive;
    return s.shown && s.active;
}

// --- The decision -----------------------------------------------------------------------------

inline constexpr uint64_t kSettleMs = 300;     // a trigger stands this long first
inline constexpr uint64_t kHoldMs = 600;       // the screen stays this long after the last one
inline constexpr uint64_t kCardKeepMs = 8000;  // a card alone keeps it up at most this long (auto)

// What started or holds the screen (bits, for the log).
enum Trigger : uint32_t {
    kScreen = 1,      // a modal screen of the game's (Inputs::modalScreen)
    kGameMenu = 2,    // a game menu screen on the floating screen (menu_button.txt `screen`)
    kTimeStop = 4,    // the game's time stopped in play (FreezePrompt.h)
    kPromptStop = 8,  // a script's prompt stop standing in play (PromptStop.h)
    kCard = 16,       // a card on the HUD (HudLayout.h)
};

struct Inputs {
    bool play = false;          // the image is the head's (the gameplay camera posed by the mod)
    int modalScreen = -1;       // the first modal screen up (kModalScreens), -1 none
    bool gameMenu = false;      // ingamemenu::GameMenuScreen: already on the floating screen
    int gameMenuScreen = -1;    // which (for the log), -1 not read
    bool timeStop = false;      // freeze::Prompt::frozen
    int promptStops = 0;        // script stops standing in play (promptstop)
    bool card = false;          // a card held on the HUD
    bool ownMenu = false;       // the mod's own VR menu has the hands: never
    gamehud::Mode hud = gamehud::Mode::On;  // game_hud.txt
};

struct Decision {
    bool show = false;      // the game's flat image on the floating screen this frame
    uint32_t why = 0;       // the triggers standing now (Trigger bits)
    bool started = false;   // the screen came up in this update (log `why`)
    bool ended = false;     // it went in this update
    uint32_t startedBy = 0; // the triggers that started it (on `started`)
};

// The triggers standing in `in` for `mode`, before settling. `up`: the screen is up now (a card
// keeps it in auto).
inline uint32_t Triggers(Mode mode, const Inputs& in, bool up) {
    if (mode == Mode::Never || !in.play || in.ownMenu) return 0;
    uint32_t bits = 0;
    if (in.modalScreen >= 0) bits |= kScreen;
    if (in.gameMenu) bits |= kGameMenu;
    if (in.timeStop) bits |= kTimeStop;
    if (in.promptStops > 0) bits |= kPromptStop;
    if (in.card) {
        const bool alone = mode == Mode::Always && in.hud != gamehud::Mode::Off;
        if (bits != 0 || up || alone) bits |= kCard;
    }
    return bits;
}

// Follows the triggers over time: settles them, holds the screen after them, and caps how long
// a card alone keeps it up in auto.
class Gate {
public:
    Decision Update(Mode mode, const Inputs& in, uint64_t nowMs) {
        Decision d;
        uint32_t bits = Triggers(mode, in, up_);
        // A card alone (nothing else waits) keeps the screen up only for a while in auto.
        if (bits == kCard && mode == Mode::Auto) {
            if (cardSince_ == 0) cardSince_ = nowMs;
            if (nowMs - cardSince_ >= kCardKeepMs) bits = 0;
        } else {
            cardSince_ = 0;
        }
        d.why = bits;
        if (bits != 0) {
            if (since_ == 0) since_ = nowMs;
            lastTrigger_ = nowMs;
            lastBits_ = bits;
        } else {
            since_ = 0;
        }
        if (mode == Mode::Never || !in.play || in.ownMenu) {
            // Out of play the floating screen is up anyway; the mod's menu is its own.
            d.ended = up_;
            up_ = false;
            since_ = 0;
            cardSince_ = 0;
            lastTrigger_ = 0;
            return d;
        }
        if (!up_) {
            // A card alone never starts it in auto (Triggers gives no card bit then).
            if (bits != 0 && nowMs - since_ >= kSettleMs) {
                up_ = true;
                d.started = true;
                d.startedBy = bits;
            }
        } else if (bits == 0 && (nowMs - lastTrigger_ >= kHoldMs || lastBits_ == kGameMenu)) {
            // A game menu screen alone ends it at once: its watch (InGameMenu.h GameMenuWatch) has
            // already waited kGameMenuCloseMs for the menu's signs to go, and the hold kept the flat
            // screen up 0.6 s more after each pause menu closed, the game already running (every
            // "flat ui: SHOWN ... a game menu screen" on 2026-12-15 ended 0.9 s later "dismissed").
            up_ = false;
            d.ended = true;
            cardSince_ = 0;
        }
        d.show = up_;
        return d;
    }

    bool up() const { return up_; }

private:
    bool up_ = false;
    uint64_t since_ = 0;        // the triggers stand since (0: none)
    uint64_t lastTrigger_ = 0;  // the last update with a trigger
    uint64_t cardSince_ = 0;    // a card alone since (auto's cap)
    uint32_t lastBits_ = 0;     // the triggers at the last update with one
};

// The triggers in words, for the log: "a modal screen (ToolUnlockFullscreen), the game's time
// stopped".
inline std::string Describe(uint32_t bits, int modalScreen, int gameMenuScreen) {
    std::string out;
    const auto add = [&](const std::string& s) {
        if (!out.empty()) out += ", ";
        out += s;
    };
    if (bits & kScreen) {
        add(std::string("a modal screen (") + gamemenu::ScreenName(modalScreen) + ")");
    }
    if (bits & kGameMenu) {
        add(std::string("a game menu screen (") +
            (gameMenuScreen >= 0 ? gamemenu::ScreenName(gameMenuScreen) : "not read") + ")");
    }
    if (bits & kTimeStop) add("the game's time stopped in play (a prompt waits)");
    if (bits & kPromptStop) add("a script's prompt stop (a new item's card)");
    if (bits & kCard) add("a card on the HUD");
    return out.empty() ? "nothing" : out;
}

}  // namespace tsv::flatui
