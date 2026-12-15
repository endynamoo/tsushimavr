#pragma once

// The flat game's progression cards taken out of play (progression.txt; the owner, 2026-12-09,
// bout 266: "I can't move because the skill menu keeps popping up. Stamp out experience,
// leveling up and the skill menu", then: "Stamp out stances and anything else that comes from
// the flat game: we're rebuilding everything for VR"). Pure logic, no game or Windows code:
// tests/game_menu_selftest.cpp. The game's side is GameMenuGame.cpp (it reads the 88 screens
// every image anyway).
//
// Bout 266: after the spirit start the story stamp's gifts (stances, techniques, tools) and the
// play's own unlocks put up the game's full-screen cards: screen 85 ToolUnlockFullscreen ("SHOWN,
// active, menu ACTIVE, options pause, takes input": a CMenu that pauses the game through
// Pause(game, 4), not a time dilation, so PromptStop.h never saw it), 83 RewardCelebration (the
// new-item card), and the techniques screen 56 HeroUpgrades when a level-up offers a technique
// point. None of them was a "menu" to the mod (IsMenuScreen), so the headset showed no floating
// screen and the player's buttons did not reach the game: the card held the game paused for
// two minutes until the owner gave up.
//
// One rule for every such card (kCards): when one is up, the mod confirms it for the player
// (A, kMostTaps times, kTapEveryMs apart, from kFirstTapMs) if it is a pausing menu, then closes
// it with the game's own Hide (+0x6F9220, the screen's TRIGGER_UI's opposite) and, if its menu is
// still active after that, the menu's own SetActive(menu, 0) (+0x7D7D10: Unpause(game, 4) and its
// input context released, as the game does when a menu goes). A card that does not pause (83 as
// a HUD card) is only hidden, at kQuietHideMs (83 and 85 at kQuickCloseMs: FastClose). Each step is logged. While a pausing card is up it
// also counts as a game menu (GameMenu.h MenuScreenUp), so the floating screen shows it and the
// player's buttons go to the game whatever happens: nobody is stuck behind a card again.
//
// progression.txt: no file (or `off`, the default for 0.2): as above, the flat game's
// progression cards are stamped out. `on`: the game's own cards stay (shown on the floating
// screen, the player's buttons to the game). `probe`: the cards are logged only.
//
// The experience itself (ProgressionXp.h, ProgressionXpGame.cpp) follows the cards' word: `off`
// stops it (no Legend level, no technique point from play), `on` leaves the game's, `probe` logs
// every change. A word of its own overrides that: `noxp` stops it, `xp` leaves the game's,
// `xpprobe` logs (so `on noxp` is the game's cards without the experience).

#include <cstdint>
#include <string>

#include "game/GameMenu.h"
#include "game/ProgressionXp.h"

namespace tsv::progression {

enum class Mode { StampOut, Game, Probe };

struct Config {
    Mode mode = Mode::StampOut;
    bool xpGiven = false;  // a word of the experience's own
    progressionxp::Mode xp = progressionxp::Mode::Block;
    bool unknown = false;
};

// The experience's mode: its own word, else the cards'.
inline progressionxp::Mode XpMode(const Config& c) {
    if (c.xpGiven) return c.xp;
    switch (c.mode) {
        case Mode::StampOut: return progressionxp::Mode::Block;
        case Mode::Game: return progressionxp::Mode::Allow;
        case Mode::Probe: return progressionxp::Mode::Probe;
    }
    return progressionxp::Mode::Block;
}

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::StampOut: return "off (the flat game's progression cards stamped out)";
        case Mode::Game: return "on (the game's own cards)";
        case Mode::Probe: return "probe (the cards logged only)";
    }
    return "?";
}

// progression.txt's text. Words, any case; `#` starts a comment; the last mode word wins.
inline Config Parse(const std::string& text) {
    Config c;
    std::string word;
    bool comment = false;
    const auto Xp = [&](progressionxp::Mode m) {
        c.xp = m;
        c.xpGiven = true;
    };
    const auto take = [&]() {
        if (word.empty()) return;
        if (word == "off" || word == "stamp" || word == "stampout") c.mode = Mode::StampOut;
        else if (word == "on" || word == "game") c.mode = Mode::Game;
        else if (word == "probe") c.mode = Mode::Probe;
        else if (word == "noxp" || word == "xpoff") Xp(progressionxp::Mode::Block);
        else if (word == "xp" || word == "xpon") Xp(progressionxp::Mode::Allow);
        else if (word == "xpprobe") Xp(progressionxp::Mode::Probe);
        else c.unknown = true;
        word.clear();
    };
    for (char ch : text) {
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
        word += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
    }
    take();
    return c;
}

// The card screens (docs/GAME-MENU.md 1.1): the new-item card, the new-tool card (stances,
// techniques, tools, gadgets), the upsell and the Legends invite. HeroUpgrades (56, the
// techniques) is a card only when the game puts it up on its own (a level-up's technique
// point): not while the game menu (31) is open, where it is the player's Techniques tab.
inline bool IsCardScreen(int id) {
    return id == 83 || id == 85 || id == 86 || id == 87;
}
inline constexpr int kHeroUpgrades = 56;
inline constexpr int kGameMenu = 31;

inline bool Up(const gamemenu::Screen& s) {
    return s.present && ((s.shown && s.active) || (s.menu && s.menuActive));
}
inline bool Pausing(const gamemenu::Screen& s) { return s.present && s.menu && s.menuActive; }

// Whether screen `id` is a card now (the game menu's own state given for 56).
inline bool CardNow(int id, const gamemenu::Screen& s, bool gameMenuOpen) {
    if (id == kHeroUpgrades) return !gameMenuOpen && Up(s);
    return IsCardScreen(id) && Up(s);
}

inline constexpr uint64_t kFirstTapMs = 400;
inline constexpr uint64_t kTapEveryMs = 400;
inline constexpr int kMostTaps = 5;              // A at 0.4 .. 2.0 s
inline constexpr uint64_t kHideMs = 2400;        // then Hide
inline constexpr uint64_t kQuietHideMs = 1500;   // a card that does not pause: Hide only
inline constexpr uint64_t kRetryMs = 800;        // Hide / SetActive(0) again this often
inline constexpr int kMostCloses = 4;            // then left to the player (the floating screen)

inline constexpr int kScreens = gamemenu::kScreenCount;

// A new item's card with item_banner.txt on (ItemBanner.h; the owner, 2026-12-10: "no pause, no
// full-screen popup"): 83 RewardCelebration and 85 ToolUnlockFullscreen get no A, and are closed
// at kQuickCloseMs, then again every kQuickRetryMs while they stay (Hide, then SetActive(0)).
inline constexpr uint64_t kQuickCloseMs = 150;
inline constexpr uint64_t kQuickRetryMs = 200;
inline bool QuickCard(int id) { return id == 83 || id == 85; }

// A kill's reward card (the owner, 2026-12-15, Mushin: "Dismembering changes the XR view like pause
// is being pressed"): a new item's or tool's card that does not pause (83 RewardCelebration "SHOWN,
// active", no menu: a kill's reward item, tsushimavr.log 11:31:38.957) waits for nobody. Under
// progression.txt off it goes at kQuickCloseMs whatever item_banner.txt says (it used to stay
// kQuietHideMs, 1.5 s, and the floating screen took the headset for 1.8 s). A pausing one keeps
// item_banner.txt's way (A, then Hide, with the banner off).
inline bool FastClose(int id, bool pausing, bool quick) { return QuickCard(id) && (quick || !pausing); }

struct Decision {
    int tapFor = -1;       // press A for this card now
    int tapNumber = 0;
    int hide = -1;         // Hide this card now
    int deactivate = -1;   // SetActive(menu, 0) for this card now
    int closeNumber = 0;
    int seen = -1;         // a card came up now (logged)
    int gone = -1;         // a card went now (logged)
    uint64_t goneAfter = 0;
    int givenUp = -1;      // closes all tried, still up (logged once)
};

// Follows the card screens. Update once per read with each screen's state; at most one action
// per update (the next read does the next card).
class Watch {
public:
    // `quick`: item_banner.txt is on (QuickCard's screens go at once, no A).
    Decision Update(const gamemenu::Screen* screens, int count, uint64_t now, Mode mode,
                    bool quick = false) {
        Decision d;
        const bool gameMenuOpen = count > kGameMenu && Up(screens[kGameMenu]);
        for (int id = 0; id < count && id < kScreens; ++id) {
            const bool card = CardNow(id, screens[id], gameMenuOpen);
            if (!card) {
                if (since_[id] && d.gone < 0) {
                    d.gone = id;
                    d.goneAfter = now - since_[id];
                }
                since_[id] = 0;
                continue;
            }
            if (!since_[id]) {
                if (d.seen >= 0) continue;  // one at a time
                since_[id] = now ? now : 1;
                taps_[id] = closes_[id] = 0;
                lastClose_[id] = 0;
                givenUp_[id] = false;
                fast_[id] = mode == Mode::StampOut && FastClose(id, Pausing(screens[id]), quick);
                d.seen = id;
                continue;
            }
            const bool pausing = Pausing(screens[id]);
            const bool fast = FastClose(id, pausing, quick);
            fast_[id] = mode == Mode::StampOut && fast;
            if (mode != Mode::StampOut) continue;
            const bool acted = d.tapFor >= 0 || d.hide >= 0 || d.deactivate >= 0;
            if (acted) continue;
            const uint64_t age = now - since_[id];
            if (pausing && !fast && taps_[id] < kMostTaps && id != kHeroUpgrades) {
                if (age >= kFirstTapMs + static_cast<uint64_t>(taps_[id]) * kTapEveryMs) {
                    d.tapFor = id;
                    d.tapNumber = ++taps_[id];
                }
                continue;
            }
            const uint64_t first = fast ? kQuickCloseMs : pausing ? kHideMs : kQuietHideMs;
            if (age < first) continue;
            if (closes_[id] >= kMostCloses) {
                if (!givenUp_[id]) {
                    givenUp_[id] = true;
                    d.givenUp = id;
                }
                continue;
            }
            if (lastClose_[id] && now - lastClose_[id] < (fast ? kQuickRetryMs : kRetryMs)) continue;
            lastClose_[id] = now;
            d.closeNumber = ++closes_[id];
            // Hide while it is shown; a menu still active after its Hide gets SetActive(0).
            if (screens[id].shown) d.hide = id;
            else if (pausing) d.deactivate = id;
            else d.hide = id;
        }
        return d;
    }

    bool Tracking(int id) const { return id >= 0 && id < kScreens && since_[id] != 0; }

    // The mod closes this card for the player at once (FastClose, not given up): it is no reason to
    // hand the headset to the floating screen (xr/FlatUi.h, GameMenuGame.cpp's modal screen).
    bool Closing(int id) const {
        return Tracking(id) && fast_[id] && !givenUp_[id];
    }

private:
    uint64_t since_[kScreens] = {};
    int taps_[kScreens] = {};
    int closes_[kScreens] = {};
    uint64_t lastClose_[kScreens] = {};
    bool givenUp_[kScreens] = {};
    bool fast_[kScreens] = {};  // on FastClose's way (progression.txt off)
};

}  // namespace tsv::progression
